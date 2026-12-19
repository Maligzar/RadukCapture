#!/usr/bin/env python3
"""focus_mcp.py - Phase 174.3: the focus history as a local MCP server.

    python tools/focus_mcp.py --history <logs>\\focus_history.jsonl

A Model Context Protocol server on stdin/stdout (JSON-RPC 2.0, one message
per line). It uses the standard library only and needs nothing online (rule 7).
It lets a model (Claude Code, or a small local model through an MCP tool
loop) read the focus history and write down proposals. It cannot move the
focuser or change a setting: the 174 principle is that the model proposes,
replay judges and the owner decides.

Tools, all read-only except the last:
  list_sweeps(night?, target?)          one line per sweep
  get_sweep(id)                         the sweep line and its followup, whole
  failure_summary()                     each failed or hand-corrected sweep, classified
  temperature_model(target?, filter?)   settled focus against focuser temperature
  replay()                              today's rules over the history (RadukCapture.exe --tool focus_replay)
  propose(change, why)                  appends to focus_proposals.md beside the history

Claude Code, in .mcp.json or `claude mcp add`:
    claude mcp add focus-history -- python tools/focus_mcp.py --history D:\\RadukCapture\\logs\\focus_history.jsonl

    python tools/focus_mcp.py --self-test
"""
import datetime
import json
import os
import shutil
import math
import subprocess
import sys

PROTOCOL = "2025-06-18"
SERVER = {"name": "raduk-focus-history", "version": "1.0"}

# The same thresholds as the app: core/FocusDirection.h (PassHasPeak) and
# core/FocusTempModel.h (Minimums). Kept in step by the self-test's cases.
PEAK_MIN_RISE = 1.15
MIN_POINTS, MIN_NIGHTS, MIN_SPAN_C, PAIR_C = 6, 2, 2.0, 1.0
# 2026-12-19, FocusTempModel.h Minimums: how far each kind of point is
# believed (steps, 1 sigma), the tube's ceiling, and the other gates.
SIGMA = {"sweep": 15.0, "hand touch": 30.0, "hand search": 400.0}
TOUCH_STEPS = 200
MAX_STEPS_PER_C, SIGNIFICANCE, HOLD_TOL_STEPS, AGREE_SIGMA = 200.0, 2.0, 132.0, 3.0
CORRECTED_STEPS = 200      # a followup moving the result this far is a hand correction


# ── The history ─────────────────────────────────────────────────────────

def read_history(path):
    sweeps, followups, bad = [], {}, 0
    if not os.path.exists(path):
        return sweeps, followups, bad
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if not line.strip():
                continue
            try:
                j = json.loads(line)
            except ValueError:
                bad += 1
                continue
            if j.get("kind") == "sweep":
                sweeps.append(j)
            elif j.get("kind") == "followup":
                followups[j.get("sweep")] = j
    return sweeps, followups, bad


def night_of(unix):
    """The evening a sweep belongs to: 02:00 is the same night as 22:00 (as FocusTempModel.h)."""
    if not unix:
        return None
    d = datetime.datetime.fromtimestamp(unix - 12 * 3600, datetime.timezone.utc)
    return d.strftime("%Y%m%d")


def sweep_night(s):
    n = night_of(s.get("unix"))
    if n:
        return n
    sid = s.get("id", "")
    return sid.split("-")[1] if sid.startswith("log-") and sid.count("-") >= 2 else None


def pass_has_peak(sc):
    """As core/FocusDirection.h PassHasPeak: the best is inside the sweep and rises 1.15x over both ends."""
    if len(sc) < 3:
        return False
    i = max(range(len(sc)), key=lambda k: sc[k])
    if i == 0 or i == len(sc) - 1:
        return False
    return sc[i] >= PEAK_MIN_RISE * sc[0] and sc[i] >= PEAK_MIN_RISE * sc[-1]


def classify(s, fu):
    """Why a sweep went wrong, from what was recorded only. None if it did not."""
    c = s.get("coarse") or {}
    out, back = c.get("out") or [], c.get("back") or []
    ab = s.get("ab") or {}
    moved = abs(fu["settled"] - s.get("result", 0)) if fu else 0
    if s.get("success") and moved < CORRECTED_STEPS:
        return None
    reasons = []
    if s.get("sky_changed") or (ab.get("verdict") or "").startswith("start stands"):
        reasons.append("fade: the target dimmed during the sweep (cloud or haze)")
    peaks = [p for p in (out, back) if any(v for v in p)]
    if peaks and not any(pass_has_peak(p) for p in peaks):
        if any(p and max(range(len(p)), key=lambda k: p[k]) in (0, len(p) - 1) for p in peaks):
            reasons.append("edge: the best score was at an end of the sweep (focus not bracketed)")
        else:
            reasons.append("plateau: no focus peak in either pass")
    bm, bu = s.get("backlash_measured", -1), s.get("backlash_in_use", -1)
    if bm is not None and bu is not None and bm > 0 and bu > 0 and abs(bm - bu) > max(50, 0.5 * bu):
        reasons.append(f"backlash: measured {bm} steps against {bu} in use")
    if not reasons:
        reasons.append("unclassified: the record does not say why")
    return reasons


# ── One run's robust fit (as core/AfRun.h, phase 174.6) ─────────────────
# A run the fit calls poor, or a failed one, teaches the temperature model
# nothing unless the owner then set the focuser by hand. Lines from 174.6 on
# carry the app's own verdict in "fit"; older lines are fitted here the same
# way. Kept in step by the self-test and tests/af_run.cpp's cases.

MIN_R2, MIN_KEPT, FAR_OFF, VISITS_DISAGREE = 0.80, 5, 0.10, 0.25


def _parabola(x, y):
    """Least squares y = A x^2 + B x + C over centred x; None if degenerate."""
    n = len(x)
    if n < 3:
        return None
    sc = max(abs(v) for v in x) or 0.0
    if sc <= 0:
        return None
    s = [0.0] * 5
    t = [0.0] * 3
    for xi, yi in zip(x, y):
        u = xi / sc
        for k in range(5):
            s[k] += u ** k
        for k in range(3):
            t[k] += yi * u ** k
    m = [[s[4], s[3], s[2], t[2]], [s[3], s[2], s[1], t[1]], [s[2], s[1], s[0], t[0]]]

    def det(a):
        return (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
                + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))
    base = [r[:3] for r in m]
    D = det(base)
    if abs(D) < 1e-12:
        return None
    sol = []
    for c in range(3):
        mc = [r[:3] for r in m]
        for r in range(3):
            mc[r][c] = m[r][3]
        sol.append(det(mc) / D)
    return sol[0] / (sc * sc), sol[1] / sc, sol[2]


def _fit_once(pts, lower_better):
    if len(pts) < 4:
        return None
    xc = sum(p[0] for p in pts) / len(pts)
    r = _parabola([p[0] - xc for p in pts], [p[1] ** 2 if lower_better else p[1] for p in pts])
    if r is None:
        return None
    A, B, C = r
    if (lower_better and not A > 0) or (not lower_better and not A < 0):
        return None
    v = xc - B / (2 * A)
    if lower_better:
        m2 = max(C - B * B / (4 * A), 1e-9)
        at = lambda x: max(0.0, A * (x - v) ** 2 + m2) ** 0.5
    else:
        vy = C - B * B / (4 * A)
        at = lambda x: vy + A * (x - v) ** 2
    ys = [p[1] for p in pts]
    mean = sum(ys) / len(ys)
    sst = sum((y - mean) ** 2 for y in ys)
    r2 = 1 - sum((p[1] - at(p[0])) ** 2 for p in pts) / sst if sst > 0 else None
    return {"vertex": v, "at": at, "r2": r2}


def run_fit(s):
    """The verdict on one sweep line: "good", "poor", "failed" or "no curve"."""
    import itertools
    if (s.get("fit") or {}).get("verdict"):
        return s["fit"]["verdict"]
    success = s.get("success") is not False
    c = s.get("coarse") or {}
    pos, out, back = c.get("pos") or [], c.get("out") or [], c.get("back") or []
    fine = s.get("fine") or {}
    pts, errs, lower = [], [], True
    if pos:
        for i, x in enumerate(pos):
            o = out[i] if i < len(out) and isinstance(out[i], (int, float)) else 0
            k = back[i] if i < len(back) and isinstance(back[i], (int, float)) else 0
            if o > 0 and k > 0:
                y = 1000.0 / (0.5 * (o + k))
                errs.append(abs(1000.0 / o - 1000.0 / k) / y)
            elif o > 0 or k > 0:
                y = 1000.0 / (o or k)
            else:
                continue
            pts.append((float(x), y))
    elif fine.get("pos"):
        lower = False
        for x, y in zip(fine.get("pos") or [], fine.get("score") or []):
            if isinstance(y, (int, float)) and y > 0:
                pts.append((float(x), float(y)))
    else:
        return "no curve" if success else "failed"
    if not success:
        return "failed"
    n = len(pts)
    max_drop = max(0, min(n // 5, n - MIN_KEPT, 3))
    best = None
    for k in range(max_drop + 1):
        cand = None
        for drop in itertools.combinations(range(n), k):
            kept = [p for i, p in enumerate(pts) if i not in drop]
            f = _fit_once(kept, lower)
            if not f:
                continue
            ys = [p[1] for p in kept]
            thr = FAR_OFF * (max(ys) - min(ys))
            if max(abs(p[1] - f["at"](p[0])) for p in kept) > thr:
                continue
            if any(abs(pts[i][1] - f["at"](pts[i][0])) <= thr for i in drop):
                continue
            sse = sum((p[1] - f["at"](p[0])) ** 2 for p in kept)
            if cand is None or sse < cand[0]:
                cand = (sse, kept)
        if cand:
            best = cand[1]
            break
    kept = best if best is not None else pts
    f = _fit_once(kept, lower)
    if not f:
        return "poor"
    xs = [p[0] for p in kept]
    if not min(xs) <= f["vertex"] <= max(xs):
        return "poor"
    if sum(1 for x in xs if x < f["vertex"]) < 2 or sum(1 for x in xs if x > f["vertex"]) < 2:
        return "poor"
    if f["r2"] is None or f["r2"] < MIN_R2:
        return "poor"
    if s.get("sky_changed") or (len(errs) >= 3 and median(errs) > VISITS_DISAGREE):
        return "poor"
    return "good"


def teaches_model(s, fu):
    if fu and fu.get("moved_from_result"):
        return True
    return run_fit(s) not in ("poor", "failed")


# ── The temperature model (as core/FocusTempModel.h) ────────────────────

def median(v):
    v = sorted(v)
    n = len(v)
    if not n:
        return None
    return v[n // 2] if n % 2 else 0.5 * (v[n // 2 - 1] + v[n // 2])


def emulator_sweep(at):
    """As FocusTempModel.h EmulatorSweep: "rig" when written, else the emulator's fixed readings."""
    rig = at.get("rig")
    if rig:
        return rig == "emulator"
    f, c = at.get("focuser_temp_c"), at.get("sensor_temp_c")
    return (isinstance(f, (int, float)) and isinstance(c, (int, float))
            and 18.19 <= f <= 18.41 and abs(c - 22.4) < 0.001)


def keeper_or_refine(s):
    """As FocusTempModel.h KeeperOrRefine: (is it one, is it the keeper)."""
    rk, msg = s.get("run_kind") or "", s.get("message") or ""
    k = rk == "keep" or msg.startswith("keeper:")
    r = rk == "refine" or msg.startswith("refine:")
    return k or r, k


def point_source(s, fu):
    """As FocusTempModel.h PointsFromHistory: where a point came from, or None."""
    moved = fu.get("moved_from_result") or 0
    success = s.get("success") is not False
    ref = fu["sweep_result"] if isinstance(fu.get("sweep_result"), (int, float)) else fu["settled"] - moved
    reach = abs(moved)
    for r in fu.get("rests") or []:
        if isinstance(r, dict) and isinstance(r.get("pos"), (int, float)):
            reach = max(reach, abs(r["pos"] - ref))
    kr, keeper = keeper_or_refine(s)
    if moved:
        return "hand search" if reach > TOUCH_STEPS else "hand touch"
    if kr:
        if not success:
            return None
        start, result = s.get("start"), s.get("result")
        if keeper and "micro move" in (s.get("message") or "") and result != start:
            return "keeper move"
        return "hold" if result == start else None
    return "sweep" if teaches_model(s, fu) else None


def temperature_points(sweeps, followups):
    pts = []
    for s in sweeps:
        fu = followups.get(s.get("id"))
        at = s.get("at") or {}
        t = at.get("focuser_temp_c")
        if fu is None or not isinstance(t, (int, float)) or not -60 <= t <= 80 or emulator_sweep(at):
            continue
        src = point_source(s, fu)
        if src is None:
            continue
        pts.append({"key": f"{at.get('target') or ''}|{at.get('filter') or ''}", "temp": float(t),
                    "settled": fu["settled"], "night": sweep_night(s), "source": src,
                    "sigma": SIGMA.get(src, SIGMA["sweep"]), "train": at.get("train") or "",
                    "seq_start": src == "hold" and "a new sequence" in (s.get("message") or ""),
                    "unix": s.get("unix") or 0})
    return pts


def weighted_median(vw):
    vw = sorted(vw)
    total = sum(w for _, w in vw)
    if not vw or total <= 0:
        return None
    acc = 0.0
    for i, (v, w) in enumerate(vw):
        acc += w
        if abs(acc - 0.5 * total) <= 1e-9 * total and i + 1 < len(vw):
            return 0.5 * (v + vw[i + 1][0])
        if acc > 0.5 * total:
            return v
    return vw[-1][0]


def fit(pts, key):
    """As FocusTempModel.h FitPoints: pairs within one night and train only, weighted by source."""
    mine = [p for p in pts if p["key"] == key]
    counts = {}
    for p in mine:
        counts[p["source"]] = counts.get(p["source"], 0) + 1
    meas = [p for p in mine if p["source"] in SIGMA]
    seg = {}
    for p in meas:
        seg.setdefault((p["night"], p["train"]), []).append(p)
    r = {"key": key, "points": len(meas), "nights": 0, "ok": False, "confident": False, "sources": counts}
    if meas:
        r["temp_range_c"] = [min(p["temp"] for p in meas), max(p["temp"] for p in meas)]
    order = sorted(seg, key=lambda k: (k[0] is None, k[0] or "", k[1]))
    slopes, widest, nights = [], 0.0, set()
    for k in order:
        ps = seg[k]
        widest = max(widest, max(p["temp"] for p in ps) - min(p["temp"] for p in ps))
        for i, a in enumerate(ps):
            for b in ps[i + 1:]:
                dt = b["temp"] - a["temp"]
                if abs(dt) >= PAIR_C:
                    slopes.append(((b["settled"] - a["settled"]) / dt, dt * dt / (a["sigma"] ** 2 + b["sigma"] ** 2)))
                    nights.add(k[0])
    r["nights"], r["pairs"] = len(nights), len(slopes)
    if meas:
        r["night_span_c"] = widest
    slope = se = None
    if slopes:
        slope = weighted_median(slopes)
        res, norm, sxx, c = [], [], 0.0, None
        for k in order:
            ps = seg[k]
            c = weighted_median([(p["settled"] - slope * p["temp"], 1 / p["sigma"] ** 2) for p in ps])
            sw = sum(1 / p["sigma"] ** 2 for p in ps)
            tbar = sum(p["temp"] / p["sigma"] ** 2 for p in ps) / sw
            for p in ps:
                e = abs(p["settled"] - (c + slope * p["temp"]))
                res.append(e)
                norm.append(e / p["sigma"])
                sxx += (p["temp"] - tbar) ** 2 / p["sigma"] ** 2
        se = max(1.0, 1.4826 * median(norm)) / math.sqrt(sxx) if sxx > 0 else float("inf")
        r.update(ok=True, steps_per_c=round(slope, 2), steps_per_c_se=round(se, 2),
                 latest_night_intercept=round(c, 1), scatter_steps=round(1.4826 * median(res), 1))
    # The keeper's holds: how steep a walk they allow.
    hold_max = hold_span = None
    hseg = {}
    for p in mine:
        if p["source"] == "hold":
            hseg.setdefault((p["night"], p["train"]), []).append(p)
    for hs in hseg.values():
        hs.sort(key=lambda p: p["unix"])
        i = 0
        while i < len(hs):
            j = i + 1
            while j < len(hs) and not hs[j]["seq_start"] and abs(hs[j]["settled"] - hs[i]["settled"]) <= HOLD_TOL_STEPS:
                j += 1
            run = hs[i:j]
            dt = max(p["temp"] for p in run) - min(p["temp"] for p in run)
            if dt >= PAIR_C:
                b = (HOLD_TOL_STEPS + max(p["settled"] for p in run) - min(p["settled"] for p in run)) / dt
                if hold_max is None or b < hold_max:
                    hold_max, hold_span = b, dt
            i = j
    if hold_max is not None:
        r["holds_allow_steps_per_c"] = round(hold_max, 1)
        r["holds_span_c"] = hold_span
    return judge(r)


def judge(r):
    """As FocusTempModel.h WhyText, in Celsius."""
    r.pop("why_not", None)
    r["confident"] = False
    slope, se, hm = r.get("steps_per_c"), r.get("steps_per_c_se"), r.get("holds_allow_steps_per_c")
    if not r["ok"]:
        r["why_not"] = f"{r['points']} point(s), no night with {PAIR_C:.0f} C between two of them"
    elif r["points"] < MIN_POINTS:
        r["why_not"] = f"{r['points']} of {MIN_POINTS} points"
    elif r["nights"] < MIN_NIGHTS:
        r["why_not"] = f"{r['nights']} of {MIN_NIGHTS} nights with a temperature change"
    elif r.get("night_span_c", 0) < MIN_SPAN_C:
        r["why_not"] = f"{r.get('night_span_c', 0):.1f} of {MIN_SPAN_C:.1f} C inside one night"
    elif abs(slope) > MAX_STEPS_PER_C:
        r["why_not"] = f"{slope:+.0f} steps/C is past the {MAX_STEPS_PER_C:.0f} a degree this tube can walk"
    elif not abs(slope) >= SIGNIFICANCE * se:
        r["why_not"] = f"{slope:+.0f} +/- {se:.0f} steps/C: the points do not pin the slope down"
    elif hm is not None and abs(slope) > hm + SIGNIFICANCE * se:
        r["why_not"] = f"the keeper held focus over {r['holds_span_c']:.1f} C at one position: under {hm:.0f} steps/C"
    elif r.get("disagrees_with"):
        r["why_not"] = f"{r['disagrees_with']} says {r['disagree_steps_per_c']:+.0f} steps/C on the same tube"
    else:
        r["confident"] = True
    return r


def fit_all(pts, keys):
    """As FocusTempModel.h FitAll: targets on one filter must agree."""
    fits = [fit(pts, k) for k in sorted({p["key"] for p in pts})]
    for a in fits:
        for b in fits:
            if a is b or not a["ok"] or not b["ok"] or a["key"].split("|", 1)[1] != b["key"].split("|", 1)[1]:
                continue
            if not (math.isfinite(a["steps_per_c_se"]) and math.isfinite(b["steps_per_c_se"])):
                continue
            se = math.hypot(a["steps_per_c_se"], b["steps_per_c_se"])
            if abs(a["steps_per_c"] - b["steps_per_c"]) > AGREE_SIGMA * se and not a.get("disagrees_with"):
                a["disagrees_with"] = b["key"].split("|")[0]
                a["disagree_steps_per_c"] = b["steps_per_c"]
    return [judge(f) for f in fits if f["key"] in keys]


# ── The tools ───────────────────────────────────────────────────────────

class Tools:
    def __init__(self, history, replay_exe=None):
        self.history = history
        self.proposals = os.path.join(os.path.dirname(os.path.abspath(history)), "focus_proposals.md")
        self.replay_exe = replay_exe

    def load(self):
        return read_history(self.history)

    def list_sweeps(self, night=None, target=None):
        sweeps, fus, bad = self.load()
        rows = []
        for s in sweeps:
            at = s.get("at") or {}
            if night and sweep_night(s) != str(night):
                continue
            if target and (at.get("target") or "").lower() != str(target).lower():
                continue
            fu = fus.get(s.get("id"))
            rows.append({"id": s.get("id"), "night": sweep_night(s), "target": at.get("target"),
                         "filter": at.get("filter"), "focuser_temp_c": at.get("focuser_temp_c"),
                         "success": s.get("success"), "start": s.get("start"), "result": s.get("result"),
                         "verdict": (s.get("ab") or {}).get("verdict"),
                         "fit": run_fit(s), "fit_r2": (s.get("fit") or {}).get("r2"),
                         "settled": fu["settled"] if fu else None,
                         "moved_from_result": fu.get("moved_from_result") if fu else None})
        return {"history": self.history, "sweeps": rows, "unreadable_lines": bad}

    def get_sweep(self, id):
        sweeps, fus, _ = self.load()
        for s in sweeps:
            if s.get("id") == id:
                return {"sweep": s, "followup": fus.get(id)}
        raise ValueError(f"no sweep with id {id!r}")

    def failure_summary(self):
        sweeps, fus, _ = self.load()
        out, counts = [], {}
        for s in sweeps:
            fu = fus.get(s.get("id"))
            why = classify(s, fu)
            if why is None:
                continue
            for w in why:
                k = w.split(":")[0]
                counts[k] = counts.get(k, 0) + 1
            out.append({"id": s.get("id"), "target": (s.get("at") or {}).get("target"),
                        "success": s.get("success"), "result": s.get("result"),
                        "settled": fu["settled"] if fu else None, "reasons": why})
        return {"sweeps_read": len(sweeps), "went_wrong": len(out), "by_reason": counts, "sweeps": out,
                "note": "Classified from the recorded curves and verdicts only. Donut and seeing are not in the record yet."}

    def temperature_model(self, target=None, filter=None):
        sweeps, fus, _ = self.load()
        pts = temperature_points(sweeps, fus)
        keys = sorted({p["key"] for p in pts})
        if target is not None:
            keys = [k for k in keys if k.split("|")[0].lower() == str(target).lower()]
        if filter is not None:
            keys = [k for k in keys if k.split("|", 1)[1].lower() == str(filter).lower()]
        return {"points": len(pts),
                "minimums": {"points": MIN_POINTS, "nights": MIN_NIGHTS, "span_c": MIN_SPAN_C,
                             "max_steps_per_c": MAX_STEPS_PER_C, "significance": SIGNIFICANCE,
                             "hold_tolerance_steps": HOLD_TOL_STEPS, "sigma_steps": SIGMA},
                "fits": fit_all(pts, set(keys))}

    def replay(self):
        # 2026-11-28: focus_replay lives inside RadukCapture.exe now
        # (RadukCapture.exe --tool focus_replay <history>); there is no
        # separate exe. replay_exe still overrides, e.g. for a test stub.
        exe = self.replay_exe
        if not exe:
            here = os.path.dirname(os.path.abspath(__file__))
            for cand in ("../build/Release/RadukCapture.exe", "../build_emu/Release/RadukCapture.exe"):
                p = os.path.normpath(os.path.join(here, cand))
                if os.path.exists(p):
                    exe = p
                    break
        if not exe:
            raise ValueError("RadukCapture.exe is not built (build_all.bat builds build\\Release\\RadukCapture.exe)")
        cmd = [exe, self.history] if self.replay_exe else [exe, "--tool", "focus_replay", self.history]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
        return {"exit_code": r.returncode, "regression": r.returncode == 1, "report": r.stdout + r.stderr,
                "note": "Replays the rules compiled into this build. A rule change is a code change: rebuild, then replay."}

    def propose(self, change, why):
        change, why = str(change).strip(), str(why).strip()
        if not change or not why:
            raise ValueError("a proposal needs both a change and a reason")
        stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
        new = not os.path.exists(self.proposals)
        with open(self.proposals, "a", encoding="utf-8") as f:
            if new:
                f.write("# Focus proposals\n\nWritten by a model reading the focus history. "
                        "Nothing here is applied until the owner accepts it and replay shows no regression.\n")
            f.write(f"\n## {stamp}: {change}\n\n{why}\n\nStatus: proposed\n")
        return {"written_to": self.proposals, "change": change}


TOOL_DEFS = [
    {"name": "list_sweeps", "description": "List autofocus sweeps from the focus history, one row each: night, target, filter, focuser temperature, start, result, the A/B verdict and where the owner settled by hand afterwards.",
     "inputSchema": {"type": "object", "properties": {"night": {"type": "string", "description": "YYYYMMDD of the evening"},
                                                         "target": {"type": "string"}}}},
    {"name": "get_sweep", "description": "One sweep's full record (the coarse curve out and back, the fine pass, the A/B, conditions) and its followup.",
     "inputSchema": {"type": "object", "properties": {"id": {"type": "string"}}, "required": ["id"]}},
    {"name": "failure_summary", "description": "Every sweep that failed or that the owner corrected by hand, classified from the record: fade, plateau, edge, backlash or unclassified.",
     "inputSchema": {"type": "object", "properties": {}}},
    {"name": "temperature_model", "description": "Settled focus against the EAF probe temperature per target and filter (Theil-Sen weighted by source: sweep, hand touch, hand search; keeper holds only bound the slope), with the data it rests on and whether it is confident enough to use.",
     "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "filter": {"type": "string"}}}},
    {"name": "replay", "description": "Run today's autofocus rules (the built focus_replay) over the whole history and report any sweep they would now end further from where the owner settled.",
     "inputSchema": {"type": "object", "properties": {}}},
    {"name": "propose", "description": "Write a proposed change to autofocus, with the reason and evidence, into focus_proposals.md for the owner. The only tool that writes; it never changes a setting or moves the focuser.",
     "inputSchema": {"type": "object", "properties": {"change": {"type": "string"}, "why": {"type": "string"}},
                     "required": ["change", "why"]}},
]


# ── The protocol ────────────────────────────────────────────────────────

def handle(tools, msg):
    """One JSON-RPC message in, the reply out (None for a notification)."""
    mid, method = msg.get("id"), msg.get("method")
    if mid is None:
        return None
    try:
        if method == "initialize":
            ver = (msg.get("params") or {}).get("protocolVersion") or PROTOCOL
            result = {"protocolVersion": ver, "capabilities": {"tools": {}}, "serverInfo": SERVER}
        elif method == "ping":
            result = {}
        elif method == "tools/list":
            result = {"tools": TOOL_DEFS}
        elif method == "tools/call":
            p = msg.get("params") or {}
            name, args = p.get("name"), p.get("arguments") or {}
            if name not in {t["name"] for t in TOOL_DEFS}:
                return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32602, "message": f"unknown tool {name}"}}
            try:
                data = getattr(tools, name)(**args)
                result = {"content": [{"type": "text", "text": json.dumps(data, indent=1)}], "isError": False}
            except (ValueError, TypeError, OSError, subprocess.SubprocessError) as e:
                result = {"content": [{"type": "text", "text": str(e)}], "isError": True}
        else:
            return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"method not found: {method}"}}
    except Exception as e:  # never die on one bad message
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32603, "message": str(e)}}
    return {"jsonrpc": "2.0", "id": mid, "result": result}


def serve(tools):
    for line in sys.stdin:
        if not line.strip():
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            sys.stdout.write(json.dumps({"jsonrpc": "2.0", "id": None,
                                         "error": {"code": -32700, "message": "parse error"}}) + "\n")
            sys.stdout.flush()
            continue
        reply = handle(tools, msg)
        if reply is not None:
            sys.stdout.write(json.dumps(reply) + "\n")
            sys.stdout.flush()
    return 0


def main(argv):
    if len(argv) >= 2 and argv[1] == "--self-test":
        return self_test()
    history, exe = None, None
    i = 1
    while i < len(argv):
        if argv[i] == "--history" and i + 1 < len(argv):
            history = argv[i + 1]; i += 2
        elif argv[i] == "--replay-exe" and i + 1 < len(argv):
            exe = argv[i + 1]; i += 2
        else:
            print(__doc__, file=sys.stderr); return 2
    if not history:
        print(__doc__, file=sys.stderr); return 2
    return serve(Tools(history, exe))


# ── Self-test ───────────────────────────────────────────────────────────

def self_test():
    import tempfile
    fails = 0

    def ok(c, what):
        nonlocal fails
        print(("  ok    " if c else "  FAIL  ") + what)
        if not c:
            fails += 1

    d = tempfile.mkdtemp()
    hist = os.path.join(d, "focus_history.jsonl")
    lines = []
    # The night of 2026-11-22: faded, no peak either way, owner moved 2,909 steps.
    night = {"kind": "sweep", "id": "1795300223-168665", "unix": 1795300223,
             "at": {"target": "Saturn", "filter": "UV/IR cut", "focuser_temp_c": 14.0},
             "success": True, "start": 168665, "result": 165984, "backlash_measured": -1, "backlash_in_use": 120,
             "coarse": {"pos": [165665, 168665, 171665], "out": [14.6, 14.8, 4.8], "back": [4.6, 4.7, 4.5]},
             "ab": {"ran": True, "verdict": "kept fit"}, "sky_changed": True}
    lines.append(night)
    lines.append({"kind": "followup", "sweep": night["id"], "settled": 168893, "moved_from_result": 2909})
    # A good sweep, left alone.
    good = {"kind": "sweep", "id": "g1", "unix": 1795310000, "at": {"target": "Saturn", "filter": "UV/IR cut", "focuser_temp_c": 13.0},
            "success": True, "start": 168000, "result": 169000,
            "coarse": {"pos": [168400, 168600, 168800, 169000, 169200, 169400, 169600],
                       "out": [5.0, 7.1, 8.9, 10.0, 8.9, 7.1, 5.0], "back": [5.1, 7.0, 9.0, 10.0, 8.8, 7.2, 4.9]},
            "ab": {"ran": False}}
    lines += [good, {"kind": "followup", "sweep": "g1", "settled": 169010}]
    # Temperature points over three nights at -120 steps/C, each night at its
    # own absolute focus (the SCT's mirror and train move it between nights),
    # plus one emulator sweep that must be left out.
    offsets = {0: 170000, 1: 152600, 2: 181000}
    for i, (t, n) in enumerate([(16, 0), (15, 0), (14, 1), (12, 1), (11, 2), (10, 2)]):
        sid = f"t{i}"
        pos = offsets[n] - 120 * (t - 10)
        lines.append({"kind": "sweep", "id": sid, "unix": 1795400000 + n * 86400 + i * 600,
                      "at": {"target": "Jupiter", "filter": "UV/IR cut", "focuser_temp_c": t}, "success": True,
                      "start": 0, "result": pos, "coarse": {"out": [1, 5, 1], "back": [1, 5, 1]}, "ab": {}})
        lines.append({"kind": "followup", "sweep": sid, "settled": pos})
    lines.append({"kind": "sweep", "id": "emu", "unix": 1795400000 + 600,
                  "at": {"target": "Jupiter", "filter": "UV/IR cut", "focuser_temp_c": 18.3, "sensor_temp_c": 22.4},
                  "success": True, "start": 0, "result": 100000, "coarse": {}, "ab": {}})
    lines.append({"kind": "followup", "sweep": "emu", "settled": 100000})
    with open(hist, "w") as f:
        for l in lines:
            f.write(json.dumps(l) + "\n")
        f.write("not json\n")
    tools = Tools(hist)

    r = handle(tools, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}})
    ok(r["result"]["capabilities"] == {"tools": {}} and r["result"]["serverInfo"]["name"], "initialize")
    ok(handle(tools, {"jsonrpc": "2.0", "method": "notifications/initialized"}) is None, "a notification gets no reply")
    r = handle(tools, {"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
    names = [t["name"] for t in r["result"]["tools"]]
    ok(names == ["list_sweeps", "get_sweep", "failure_summary", "temperature_model", "replay", "propose"], "six tools listed")

    def call(name, **args):
        rr = handle(tools, {"jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": {"name": name, "arguments": args}})
        res = rr["result"]
        return res["isError"], (res["content"][0]["text"] if res["isError"] else json.loads(res["content"][0]["text"]))

    err, ls = call("list_sweeps", target="saturn")
    ok(not err and len(ls["sweeps"]) == 2 and ls["unreadable_lines"] == 1, "list_sweeps filters by target, counts bad lines")
    ok(ls["sweeps"][0]["night"] == "20261121" and ls["sweeps"][0]["settled"] == 168893, "the night and where the owner settled")
    err, g = call("get_sweep", id="g1")
    ok(not err and g["followup"]["settled"] == 169010, "get_sweep returns the sweep and its followup")
    err, msg = call("get_sweep", id="nope")
    ok(err and "no sweep" in msg, "an unknown id is a tool error, not a crash")

    err, fs = call("failure_summary")
    ok(not err and fs["went_wrong"] == 1 and fs["sweeps"][0]["id"] == night["id"], "only the corrected sweep went wrong")
    rs = " ".join(fs["sweeps"][0]["reasons"])
    ok("fade" in rs and "plateau" in rs and "edge" not in rs, "the night: fade, and no peak in either pass")
    ok(pass_has_peak([5, 14, 5]) and not pass_has_peak([14.6, 14.6, 4.8]) and not pass_has_peak([4, 5]),
       "peak test as core/FocusDirection.h")

    err, tm = call("temperature_model", target="Jupiter")
    f = tm["fits"][0]
    ok(not err and f["confident"] and abs(f["steps_per_c"] + 120) < 1 and f["nights"] == 3 and f["points"] == 6,
       "Jupiter: -120 steps/C within each night, the emulator's sweep left out, confident")
    ok(run_fit(good) == "good", "a clean seven-point sweep fits as good")
    ok(run_fit(night) == "poor" and teaches_model(night, {"moved_from_result": 2909}),
       "a poor run teaches the model only because the owner moved the focuser")
    ok(not teaches_model(night, {"moved_from_result": 0}), "a poor run left alone is kept out of the model")
    ok(run_fit({"fit": {"verdict": "failed"}}) == "failed", "the app's own recorded verdict wins")
    err, tm = call("temperature_model", target="Saturn")
    ok(not tm["fits"][0]["confident"] and "points" in tm["fits"][0]["why_not"], "Saturn: two points, not confident")
    ok(tm["fits"][0]["sources"] == {"hand search": 1, "sweep": 1}, "the corrected night is a hand search, g1 a sweep")
    ok(weighted_median([(1, 1), (3, 1), (2, 1), (4, 1)]) == 2.5 and weighted_median([(1, 1), (100, 10)]) == 100,
       "weighted median as FocusTempModel.h")
    ok(point_source({"run_kind": "keep", "message": "keeper: not moving", "start": 5, "result": 5, "success": True},
                    {"settled": 5}) == "hold", "a keeper look is a hold")
    ok(point_source({"message": "keeper: a new sequence", "start": 5, "result": 5}, {"settled": 5}) == "hold",
       "a keeper line from before run_kind is a hold too")
    ok(point_source({"run_kind": "keep", "message": "keeper: micro move +20 steps", "start": 5, "result": 25},
                    {"settled": 25}) == "keeper move", "a keeper move is never evidence")
    ok(point_source({}, {"settled": 10030, "sweep_result": 10000, "moved_from_result": 30}) == "hand touch"
       and point_source({}, {"settled": 10030, "sweep_result": 10000, "moved_from_result": 30,
                             "rests": [{"pos": 16000}]}) == "hand search", "a hunt by its rests")
    # The rig's own history (tests/data/focus_temp): nothing confident any more.
    fixture = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "data", "focus_temp",
                           "focus_history_2026-12-19.jsonl")
    if os.path.exists(fixture):
        rt = Tools(fixture).temperature_model()
        by = {f["key"]: f for f in rt["fits"]}
        sat, jup = by["Saturn|UV/IR cut"], by["Jupiter|UV/IR cut"]
        ok(not sat["confident"] and "past the 200" in sat["why_not"] and not jup["confident"]
           and abs(jup["holds_allow_steps_per_c"] - 66) < 0.5,
           "rig history: Saturn past the ceiling, Jupiter not trusted, its holds allow 66 steps/C (as the C++)")
    else:
        ok(False, "the rig history fixture is in tests/data/focus_temp")

    err, msg = call("replay")
    ok(("not built" in msg) if err else ("report" in msg), "replay runs the app's focus_replay, or says it is not built")

    err, p = call("propose", change="Narrow the sweep to 1500 steps on Jupiter", why="six sweeps settled within 300 steps of the model")
    ok(not err and os.path.exists(p["written_to"]), "propose writes focus_proposals.md")
    text = open(p["written_to"]).read()
    ok("Status: proposed" in text and "Nothing here is applied" in text, "with its status and the warning")
    err, msg = call("propose", change="x", why="")
    ok(err, "a proposal without a reason is refused")

    r = handle(tools, {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "move_focuser", "arguments": {}}})
    ok("error" in r, "there is no tool that moves anything")
    r = handle(tools, {"jsonrpc": "2.0", "id": 4, "method": "resources/list"})
    ok(r["error"]["code"] == -32601, "unknown methods answer method-not-found")

    # The real stdio loop, end to end.
    proc = subprocess.run([sys.executable, os.path.abspath(__file__), "--history", hist],
                          input='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}\n'
                                '{"jsonrpc":"2.0","method":"notifications/initialized"}\n'
                                'garbage\n'
                                '{"jsonrpc":"2.0","id":2,"method":"tools/list"}\n',
                          capture_output=True, text=True, timeout=30)
    replies = [json.loads(l) for l in proc.stdout.splitlines() if l.strip()]
    ok(len(replies) == 3 and replies[1]["error"]["code"] == -32700 and len(replies[2]["result"]["tools"]) == 6,
       "over stdio: initialize, a parse error, tools/list")

    print("ALL CHECKS PASSED" if fails == 0 else f"{fails} CHECK(S) FAILED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
