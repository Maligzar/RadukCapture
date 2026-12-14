// ============================================================
// af_monte_carlo.cpp -- a Monte Carlo harness for autofocus (2026-12-13)
//
// Autofocus is judged here against a KNOWN true focus, thousands of times,
// with the things that make it hard drawn at random each time: frame
// noise, seeing that is correlated over time (an AR(1) process, sampled at
// the frames the render loop scores: about 27 a second from a 215 fps ROI,
// each averaged over its exposure; see Camera), a slow fade in the light, thermal
// focus drift during the pass, the width, asymmetry and shape of the
// focus curve, the true microns a step (the mechanical estimate is +/-17%), and
// the mechanism's repeatability. Every routine decision is made by the
// app's own pure functions (FocusDirection.h, FocusFineFit.h,
// FocusRefine.h); only the sky and the focuser are simulated.
//
// It compares, on the same draws:
//   OLD    the 161.4 fine pass: span from the coarse curve, one burst of
//          20 frames a point, 75th percentile, log-parabola / three-point
//          fit, bootstrap error bar.
//   OLD capped   the same with the span capped at 8 focus zones.
//   198 fit      the capped span fitted by the phase-198 weighted Huber
//                parabola through 1/score (what the review suggested).
//   NEW    span capped at 8 focus zones, 4 batches of 5 frames 0.25 s
//          apart, the asymmetric Lorentzian with a floor (FocusFineFit.h)
//          with its profile error bar when it is confident, else the old
//          fit flagged. Variants: one burst, batches 1 s apart, the
//          median as the point's score, 9 points.
//   REFINE the 198 REFINE (the default AUTO FOCUS) from a start near
//          focus: probes one zone apart, ScorePoint, FitPeakRobust,
//          DecideMove; with one burst, with batches, and with 7 probes
//          and the asymmetric fit (AutofocusRefineFit=asymmetric).
//
// It reports, for each: success (final position within half a focus
// zone of true focus), median and 95th-percentile error, false successes
// (claimed a fit, ended more than half a zone off), and how honest the
// error bar is (the share of runs whose true error lies within the
// reported 1 and 2 sigma; 68% and 95% would be honest). Since 2026-12-14
// the NEW pass reports a 68% and a 95% bar, calibrated here
// (FocusFineFit.h point 5), and both are gated; its profile half-width,
// the bar before, is printed beside them.
//
// Then the frame rate: the app at 215 fps on a ROI, the same scoring every
// frame, and a 20 fps full frame with 50 ms exposures (each frame scored
// once, and as the feed did before 2026-12-14, the same frame twice).
// AF_MC_EXPERIMENT=spacing adds the batches' count and spacing at both.
//
// The table it prints is the one in wiki/Autofocus.md, section 15 ("The
// Monte Carlo harness"). Gates below hold the NEW pass to what it showed
// on 2026-12-13 and 2026-12-14, so a change that makes it worse fails the build.
//
// Build: tests/run-tests.ps1 (af_monte_carlo). A different seed or more
// trials: AF_MC_SEED=..., AF_MC_TRIALS=... in the environment. AF_MC_OFF=asym,drift,rep,fade,seeing
// switches effects off one at a time; AF_MC_POWER=p changes the curve's shape.
// AF_MC_FPS, AF_MC_EXPOSURE_MS, AF_MC_SCORE_CAP set the camera (see Camera);
// AF_MC_QUICK=1 runs the NEW pass alone, AF_MC_DUMP=file writes its runs.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/FocusOptics.h"
#include "core/FocusRefine.h"
#include "core/FocusDirection.h"
#include "core/FocusFineFit.h"

using namespace raduk::core;
namespace optics = raduk::core::optics;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}

// ── The camera and the render loop ──────────────────────────────
// The fine pass scores the NEWEST frame each time the render loop's
// fast-score tick comes round (AutofocusFeed.h, kFastIntervalSec, 33 ms):
// at most about 30 scores a second however fast the camera runs, and
// only as fast as the camera when it is slower. At 215 fps a 33 ms tick
// lands on every 8th frame (37 ms apart, 27 scores a second).
// AF_MC_FPS (camera frames a second, default 215: Jupiter on a ROI),
// AF_MC_EXPOSURE_MS (default 1000/fps, capped at 3.3 ms when fps > 200),
// AF_MC_SCORE_CAP (the tick, scores a second; 0 scores every frame).
struct Camera {
    double fps = 215.0;
    double expS = 0.0033;
    double cap = 30.0;
    bool repeats = false;     // the feed before 2026-12-14: a slow camera's frame scored again on the next tick
    const char* label = "215 fps ROI, 3.3 ms";
    double ScoreDt() const {
        const double frame = 1.0 / fps;
        if (repeats && cap > 0) return 1.0 / cap;
        if (cap <= 0) return frame;
        const double tick = (std::max)(1.0 / cap, frame);
        return std::ceil(tick / frame - 1e-9) * frame;
    }
    double ScoresPerSecond() const { return 1.0 / ScoreDt(); }
};
static Camera MakeCamera(double fps, double expMs, double cap, const char* label) {
    Camera c; c.fps = fps; c.cap = cap; c.label = label;
    c.expS = (std::min)(expMs / 1000.0, 1.0 / fps);
    return c;
}
static Camera g_cam = [] {
    double fps = 215.0, cap = 30.0, expMs = -1;
    if (const char* e = std::getenv("AF_MC_FPS")) fps = (std::max)(1.0, std::atof(e));
    if (const char* e = std::getenv("AF_MC_SCORE_CAP")) cap = (std::max)(0.0, std::atof(e));
    if (const char* e = std::getenv("AF_MC_EXPOSURE_MS")) expMs = std::atof(e);
    if (expMs <= 0) expMs = fps > 200 ? 3.3 : 1000.0 / fps;
    return MakeCamera(fps, expMs, cap, "from the environment");
}();

// ── The simulated sky and focuser ───────────────────────────────
struct Sky {
    double F0 = 0;          // true focus at t = 0, steps
    double driftV = 0;      // thermal drift, steps a second
    double zoneTrue = 66;   // the true focus zone, steps (4.88 lambda N^2 / true um a step)
    double hwL = 80, hwR = 80;   // the edge metric's half width at half height, each side, steps
    double floor0 = 0.05;   // the score of a hopelessly blurred frame, over the peak
    double qBar = 0.4;      // mean seeing blur, in units of the half width squared
    double qLogSd = 0.5;    // its log scatter frame to frame
    double tau = 0.5;       // seeing correlation time, s
    double noise = 0.03;    // independent frame noise, fraction
    double fadeRate = 0;    // the light's change, per second (exponential)
    double rep = 5;         // the focuser's landing scatter, steps
    double hfd0 = 141;      // the coarse metric's in-focus HFD, px (Jupiter's disc)
    double pxPerStep = 0.185;   // blur px a step at the true um a step
    double power = 1.0;     // the curve's exponent: 1 a Lorentzian (drawn; AF_MC_POWER fixes it)
    double frameDt = 1.0 / 30.0;   // between scored frames, s (the Camera below sets it)
    double expS = 0.0033;          // a frame's exposure, s
    double framePeriod = 0;        // > 0: the camera's frame period, for the repeats model
    long long lastFrame = -1; double lastX = 1e18, lastScore = 0;

    double t = 0;           // seconds into the run
    double z = 0;           // the seeing's AR(1) state, unit variance
    std::mt19937 rng;
    std::normal_distribution<double> N01{0.0, 1.0};

    double Focus() const { return F0 + driftV * t; }
    void Advance(double dt) {
        // The AR(1) seeing over dt, exactly: rho = exp(-dt / tau).
        if (dt <= 0) return;
        const double rho = std::exp(-dt / tau);
        z = rho * z + std::sqrt(1.0 - rho * rho) * N01(rng);
        t += dt;
    }
    // One scored frame: the time to the next scored frame, then the
    // exposure, over which the seeing is averaged (5 ms slices). A 3.3 ms
    // ROI frame freezes the seeing; a 50 ms full frame smooths it.
    double FrameQuality() {
        Advance(frameDt - expS);
        const int m = (std::max)(1, (int)std::ceil(expS / 0.005 - 1e-9));
        double qs = 0;
        for (int j = 0; j < m; ++j) {
            Advance(expS / m);
            qs += qBar * std::exp(qLogSd * z - 0.5 * qLogSd * qLogSd);
        }
        return qs / m;
    }
    double Land(int pos) { return pos + rep * N01(rng); }
    // One edge-metric frame with the mirror at x.
    double EdgeFrame(double x) {
        if (framePeriod > 0) {
            // The old feed: the tick's newest frame, the same one again when
            // the camera has not delivered a new one since the last tick.
            const long long k = (long long)std::floor((t + frameDt) / framePeriod);
            if (k == lastFrame && x == lastX) { Advance(frameDt); return lastScore; }
            lastFrame = k; lastX = x;
            lastScore = EdgeFrameNow(x);
            return lastScore;
        }
        return EdgeFrameNow(x);
    }
    double EdgeFrameNow(double x) {
        const double q = FrameQuality();
        const double d = x - Focus();
        const double u = d / (d < 0 ? hwL : hwR);
        double s = floor0 + (1.0 - floor0) * std::pow((1.0 + qBar) / (1.0 + q + u * u), power);
        s *= std::exp(fadeRate * t) * (1.0 + noise * N01(rng));
        return (std::max)(1e-6, s);
    }
    // One coarse (1000/HFD) reading.
    double CoarseFrame(double x) {
        Advance(frameDt);
        const double b = 0.747 * pxPerStep * (x - Focus());
        const double h = std::sqrt(hfd0 * hfd0 + b * b);
        return 1000.0 / h * std::exp(fadeRate * t) * (1.0 + 0.02 * N01(rng));
    }
};

static Sky Draw(std::mt19937& rng, const Camera& cam = g_cam) {
    Sky s;
    auto U = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
    s.rng.seed(rng());
    const double um = U(optics::kUmPerStepMin, optics::kUmPerStepMax);
    s.zoneTrue = optics::CriticalZoneUm(optics::kFocalRatio) / um;
    s.pxPerStep = optics::BlurArcsecPerStep(um) / 0.223;
    const double hw = U(0.6, 2.0) * s.zoneTrue;
    const double asym = U(-0.3, 0.3);
    s.hwL = hw * (1.0 - asym); s.hwR = hw * (1.0 + asym);
    s.floor0 = U(0.02, 0.15);
    s.qBar = U(0.1, 1.0);
    s.qLogSd = U(0.3, 0.8);
    s.tau = std::exp(U(std::log(0.05), std::log(2.0)));
    s.noise = U(0.01, 0.05);
    s.fadeRate = U(-0.01, 0.003);
    s.driftV = U(-0.3, 0.3);
    s.rep = U(0.0, 10.0);
    s.F0 = 0.0;
    s.frameDt = cam.ScoreDt();
    s.expS = cam.expS;
    if (cam.repeats) { s.framePeriod = 1.0 / cam.fps; s.expS = (std::min)(s.expS, s.frameDt); }
    // The curve's shape. A blurred edge's gradient energy falls as 1/w, a
    // point's as 1/w^4, so a planet's real exponent lies somewhere between;
    // 1 (a Lorentzian) is what the asymmetric fit assumes. AF_MC_POWER=0.5
    // or 2 tests the fit on curves it does not assume.
    // By default it is drawn, log-uniform from 0.5 to 2, for every sky.
    s.power = std::exp(U(std::log(0.5), std::log(2.0)));
    if (const char* pw = std::getenv("AF_MC_POWER")) s.power = (std::max)(0.25, std::atof(pw));
    // One effect at a time off, to see what each costs: AF_MC_OFF=asym,drift,rep,fade,seeing
    if (const char* off = std::getenv("AF_MC_OFF")) {
        const std::string o = off;
        if (o.find("asym") != std::string::npos) s.hwL = s.hwR = hw;
        if (o.find("drift") != std::string::npos) s.driftV = 0;
        if (o.find("rep") != std::string::npos) s.rep = 0;
        if (o.find("fade") != std::string::npos) s.fadeRate = 0;
        if (o.find("seeing") != std::string::npos) s.qLogSd = 0.0;
    }
    return s;
}

// ── The routine's side, using the app's functions ───────────────
struct Settings {
    const char* name = "";
    int  points = 7;
    int  batches = 1;          // 1: one burst
    int  framesPerPoint = 20;
    double gapS = 1.0;         // between batches
    float percentile = 0.75f;
    bool zoneCap = false;
    bool newFit = false;
    int  fitMode = 0;          // 0 FitFineConfident; 1 the 198 weighted parabola through 1/score over all points
    Camera cam = g_cam;        // the camera and the scoring rate
    FILE* dump = nullptr;      // AF_MC_DUMP: each run's error, sigma, spacing, confident, zone
};
// The fine fit's shape exponents: the app's (FinePowers) unless
// AF_MC_FITPOWERS lists others, e.g. "1" for the plain Lorentzian.
static std::vector<double> FitPowers() {
    static const std::vector<double> p = [] {
        std::vector<double> v;
        if (const char* e = std::getenv("AF_MC_FITPOWERS")) {
            std::string str = e; size_t q = 0;
            while (q < str.size()) {
                size_t c = str.find(',', q); if (c == std::string::npos) c = str.size();
                const double x = std::atof(str.substr(q, c - q).c_str());
                if (x > 0) v.push_back(x);
                q = c + 1;
            }
        }
        return v.empty() ? FinePowers() : v;
    }();
    return p;
}
static constexpr double kMoveSettleS = 2.6;   // a move with its take-up plus the 600 ms settle
static constexpr int kZoneSteps = 66;         // the mechanical estimate the app uses

struct Collected { std::vector<float> frames; std::vector<int> batch; };
static Collected Collect(Sky& sky, double at, const Settings& st) {
    Collected c;
    const int per = (st.framesPerPoint + st.batches - 1) / st.batches;
    for (int b = 0; b < st.batches; ++b) {
        if (b > 0) sky.Advance(st.gapS);
        for (int k = 0; k < per; ++k) { c.frames.push_back((float)sky.EdgeFrame(at)); c.batch.push_back(b); }
    }
    return c;
}

struct Outcome {
    bool   result = false;    // the fine pass gave a position
    bool   confident = false;
    double pos = 0, sigma = -1, err = 0;
    double midFocus = 0;      // true focus halfway through the pass
    double spacing = 0;       // the fine points' spacing, steps
    double sigma95 = -1;      // the 95% bar, when the pass reports one
    double profileSigma = -1; // the NEW fit's profile half-width (the bar before 2026-12-14)
    double seconds = 0;
};

// The coarse sweep: 11 points across +/-3000 of the start, out and back
// averaged, 3 frames a point; PeakWindow3 for the peak.
static double Coarse(Sky& sky, double start, std::vector<int>& cp, std::vector<float>& cs) {
    cp.clear(); cs.clear();
    const int n = 11, range = 6000;
    std::vector<double> out((size_t)n), back((size_t)n);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            const int k = pass == 0 ? i : n - 1 - i;
            const double x = start - range / 2 + (double)range * k / (n - 1);
            sky.Advance(1.5);
            const double at = sky.Land((int)std::lround(x));
            double s = 0;
            for (int f = 0; f < 3; ++f) s += sky.CoarseFrame(at);
            (pass == 0 ? out : back)[(size_t)k] = s / 3.0;
        }
    for (int i = 0; i < n; ++i) {
        cp.push_back((int)std::lround(start - range / 2 + (double)range * i / (n - 1)));
        cs.push_back((float)(0.5 * (out[(size_t)i] + back[(size_t)i])));
    }
    const CurvePeak pk = PeakWindow3(cp, cs);
    if (pk.ok) return pk.pos;
    int b = 0;
    for (int i = 1; i < n; ++i) if (cs[(size_t)i] > cs[(size_t)b]) b = i;
    return cp[(size_t)b];
}

static Outcome FinePass(Sky& sky, int center, int span, const Settings& st, int* endBest) {
    Outcome o;
    const double t0 = sky.t;
    std::vector<int> pos = FineSweepPositions(center, span, st.points, 1, -100000, 100000);
    const int n = (int)pos.size();
    if (n >= 2) o.spacing = pos[1] - pos[0];
    std::vector<Collected> col((size_t)n);
    std::vector<double> tAt((size_t)n);
    for (int i : FineVisitOrder(n)) {
        sky.Advance(kMoveSettleS);
        const double at = sky.Land(pos[(size_t)i]);
        col[(size_t)i] = Collect(sky, at, st);
        tAt[(size_t)i] = sky.t;
    }
    const size_t c = (size_t)(n / 2);
    sky.Advance(kMoveSettleS);
    const Collected again = Collect(sky, sky.Land(pos[c]), st);
    const double tEnd = sky.t;
    o.midFocus = sky.F0 + sky.driftV * 0.5 * (t0 + tEnd);
    const float first = ScorePercentile(col[c].frames, st.percentile);
    const float ratio = FadeRatio(first, ScorePercentile(again.frames, st.percentile));
    const RepeatAction ra = RepeatVerdict(ratio);
    o.seconds = sky.t - t0;
    if (ra == RepeatAction::GiveUp) return o;
    if (ra == RepeatAction::Detrend)
        for (int i = 0; i < n; ++i) {
            const float f = (float)DetrendFactor(ratio, tAt[(size_t)i], tAt[c], tEnd);
            for (float& v : col[(size_t)i].frames) v *= f;
        }
    if (!st.newFit) {
        std::vector<float> sc((size_t)n);
        std::vector<std::vector<float>> fr((size_t)n);
        for (int i = 0; i < n; ++i) { sc[(size_t)i] = ScorePercentile(col[(size_t)i].frames, st.percentile); fr[(size_t)i] = col[(size_t)i].frames; }
        const FinePeak fp = FitFinePeak(pos, sc);
        if (!fp.bracketed) { if (endBest) *endBest = pos[(size_t)fp.bestIndex]; return o; }
        o.result = true;
        o.pos = fp.ok ? fp.pos : pos[(size_t)fp.bestIndex];
        const FineError fe = BootstrapFinePeak(pos, fr, st.percentile, 100);
        o.sigma = fe.ok ? fe.sigma : -1;
        o.confident = fe.ok;   // the old pass had no notion of confidence: a bar was its claim
        return o;
    }
    std::vector<BatchedPoint> pts((size_t)n);
    for (int i = 0; i < n; ++i)
        pts[(size_t)i] = ScoreBatched(col[(size_t)i].frames, st.batches > 1 ? col[(size_t)i].batch : std::vector<int>{}, st.percentile);
    o.midFocus = sky.F0 + sky.driftV * 0.5 * (t0 + tEnd);
    if (st.fitMode > 0) {
        double top = 0; int bi = 0;
        for (int i = 0; i < n; ++i) if (pts[(size_t)i].score > top) { top = pts[(size_t)i].score; bi = i; }
        if (bi == 0 || bi == n - 1) { if (endBest) *endBest = pos[(size_t)bi]; return o; }
        std::vector<double> x, y, w;
        for (int i = 0; i < n; ++i) {
            x.push_back(pos[(size_t)i]); y.push_back(pts[(size_t)i].score); w.push_back(1.0 / (pts[(size_t)i].se * pts[(size_t)i].se));
        }
        const refine::PeakFit f = refine::FitPeakRobust(x, y, w);
        o.result = true; o.confident = f.ok;
        o.pos = f.ok ? f.vertex : pos[(size_t)bi]; o.sigma = f.ok ? f.sigma : -1;
        return o;
    }
    const FineFit ff = FitFineConfident(pos, pts, FitPowers());
    if (!ff.bracketed) { if (endBest) *endBest = pos[(size_t)ff.bestIndex]; return o; }
    o.result = ff.ok;
    o.pos = ff.pos;
    o.confident = ff.confident;
    o.sigma = ff.sigma;
    o.sigma95 = ff.sigma95;
    o.profileSigma = ff.confident ? ff.profileSigma : -1;
    if (!ff.confident && ff.ok) {
        // As the routine does: a lower-confidence result's bar is the larger
        // of the fit's and the bootstrap's.
        std::vector<std::vector<float>> fr((size_t)n);
        for (int i = 0; i < n; ++i) fr[(size_t)i] = col[(size_t)i].frames;
        const FineError fe = BootstrapFinePeak(pos, fr, st.percentile, 100);
        o.sigma = (std::max)(fe.ok ? fe.sigma : 0.0, ff.sigma);
        o.sigma95 = kFineBar95 * o.sigma;
    }
    return o;
}

struct Tally {
    std::string name;
    int runs = 0, success = 0, results = 0, falseSuccess = 0, claims = 0, in1 = 0, in2 = 0, withBar = 0;
    int in95 = 0, with95 = 0;          // the 95% bar, where there is one
    int inP1 = 0, inP2 = 0, withP = 0; // the profile half-width alone (the NEW bar before 2026-12-14)
    std::vector<double> err;   // |error| in true zones
    std::vector<double> z;     // |error| over the reported sigma, runs with a bar
    std::vector<double> zc;    // the same, confident results only
    double seconds = 0;
    void Add(const Outcome& o, double halfZone, double zone, double finalErr) {
        ++runs;
        seconds += o.seconds;
        const double a = std::fabs(finalErr);
        err.push_back(a / zone);
        if (a <= halfZone) ++success;
        if (o.result) ++results;
        if (o.result && o.confident) {
            ++claims;
            if (a > halfZone) ++falseSuccess;
        }
        if (o.result && o.sigma > 0) {
            ++withBar;
            z.push_back(std::fabs(o.err) / o.sigma);
            if (o.confident) zc.push_back(std::fabs(o.err) / o.sigma);
            if (std::fabs(o.err) <= o.sigma) ++in1;
            if (std::fabs(o.err) <= 2 * o.sigma) ++in2;
            if (o.sigma95 > 0) { ++with95; if (std::fabs(o.err) <= o.sigma95) ++in95; }
        }
        if (o.result && o.profileSigma > 0) {
            ++withP;
            if (std::fabs(o.err) <= o.profileSigma) ++inP1;
            if (std::fabs(o.err) <= 2 * o.profileSigma) ++inP2;
        }
    }
    double Pct(double q) {
        if (err.empty()) return 0;
        std::vector<double> e = err;
        std::sort(e.begin(), e.end());
        return e[(size_t)(q * (e.size() - 1))];
    }
    // The multiple of the reported sigma that holds the true error in a
    // share q of runs: 1.00 at 68% and 1.96 at 95% for an honest 1-sigma bar.
    double ZAt(double q, bool confidentOnly = false) {
        const std::vector<double>& src = confidentOnly ? zc : z;
        if (src.empty()) return 0;
        std::vector<double> e = src;
        std::sort(e.begin(), e.end());
        return e[(size_t)(q * (e.size() - 1))];
    }
    double Cov(int a, int b) const { return 100.0 * a / (std::max)(1, b); }
    void PrintBars() {
        if (with95 > 0)
            std::printf("  %-26s   its 68%% bar holds the true error in %4.1f%% of runs, its 95%% bar in %4.1f%%",
                        "", Cov(in1, withBar), Cov(in95, with95));
        if (withP > 0)
            std::printf("; the profile alone (before): %4.1f%% at 1 sigma, %4.1f%% at 2", Cov(inP1, withP), Cov(inP2, withP));
        if (with95 > 0 || withP > 0) std::printf("\n");
    }
    void Print() {
        std::printf("  %-26s success %5.1f%%  |err| median %.2f zones, p95 %.2f  false success %4.1f%% of claims"
                    "  bar coverage 1s %4.1f%% 2s %4.1f%% (k68 %.2f k95 %.2f; confident %.2f %.2f)  %.0f s a pass\n",
                    name.c_str(), 100.0 * success / (std::max)(1, runs), Pct(0.5), Pct(0.95),
                    100.0 * falseSuccess / (std::max)(1, claims),
                    100.0 * in1 / (std::max)(1, withBar), 100.0 * in2 / (std::max)(1, withBar),
                    ZAt(0.68), ZAt(0.95), ZAt(0.68, true), ZAt(0.95, true), seconds / (std::max)(1, runs));
        PrintBars();
    }
};

// The sweep with its fine pass, as AutofocusRoutine runs it (a second
// fine pass at the end point when the first does not bracket; the coarse
// result kept when the fine pass gives none).
static void RunSweep(unsigned seed, int trials, const Settings& st, Tally& t) {
    std::mt19937 rng(seed);
    for (int k = 0; k < trials; ++k) {
        Sky sky = Draw(rng, st.cam);
        std::uniform_real_distribution<double> U(-2500, 2500);
        const double start = sky.F0 + U(rng);
        std::vector<int> cp;
        std::vector<float> cs;
        const double coarse = Coarse(sky, start, cp, cs);
        int span = FineSpanFrom(cp, cs, 200);
        if (st.zoneCap) span = CapFineSpanToZone(span, kZoneSteps);
        int endBest = -1;
        Outcome o = FinePass(sky, (int)std::lround(coarse), span, st, &endBest);
        if (!o.result && endBest >= 0) {
            const double secs = o.seconds;
            o = FinePass(sky, endBest, span, st, nullptr);
            o.seconds += secs;
        }
        const double finalPos = o.result ? o.pos : coarse;
        const double landed = sky.Land((int)std::lround(finalPos));
        sky.Advance(kMoveSettleS);
        o.err = finalPos - o.midFocus;
        t.Add(o, 0.5 * sky.zoneTrue, sky.zoneTrue, landed - sky.Focus());
        if (st.dump && o.result)
            std::fprintf(st.dump, "%.3f %.3f %.1f %d %.2f %.3f\n", o.err, o.sigma, o.spacing, o.confident ? 1 : 0, sky.zoneTrue, o.profileSigma);
    }
}

// REFINE from a start near focus, as RunRefine does it (one direction,
// no slack model, the widening and the post-move check left out: what is
// judged is the fit and the decision).
// each: probes each side; asym: the asymmetric Lorentzian (FocusFineFit.h)
// in place of the 198 parabola, an experiment, not what the app runs.
static void RunRefineMc(unsigned seed, int trials, int batches, Tally& t, int each = 2, bool asym = false,
                        const Camera& cam = g_cam) {
    std::mt19937 rng(seed);
    Settings st;
    st.batches = batches;
    for (int k = 0; k < trials; ++k) {
        Sky sky = Draw(rng, cam);
        std::normal_distribution<double> N(0.0, 0.75 * sky.zoneTrue);   // already near focus, as REFINE expects
        const int start = (int)std::lround(sky.F0 + N(rng));
        const refine::Zone z = refine::ResolveZone(10.0, 0, 0);
        const std::vector<int> probes = refine::RefineProbes(start, z.steps, 1, each, -100000, 100000);
        std::vector<double> xs, ys, ws;
        const double t0 = sky.t;
        for (int p : probes) {
            sky.Advance(kMoveSettleS);
            const Collected c = Collect(sky, sky.Land(p), st);
            std::vector<double> d(c.frames.begin(), c.frames.end());
            refine::PointScore ps = batches > 1
                ? refine::ScorePointBatched(d, c.batch)
                : refine::ScorePoint(d);
            xs.push_back(p); ys.push_back(ps.score); ws.push_back(ps.ok ? ps.weight : 0.0);
        }
        refine::PeakFit fit;
        if (asym) {
            std::vector<double> w2;
            for (double w : ws) w2.push_back(w);
            const AsymFit a = FitAsymLorentz(xs, ys, w2, kFineMinWidthSpacings * z.steps, kFineMaxWidthSpacings * z.steps, FitPowers());
            fit.ok = a.ok; fit.vertex = a.vertex; fit.sigma = a.sigma; fit.n = (int)xs.size();
        } else {
            fit = refine::FitPeakRobust(xs, ys, ws);
        }
        const refine::MoveDecision d = refine::DecideMove(start, fit, z, (std::max)(z.Half(), 100), -100000, 100000);
        Outcome o;
        o.seconds = sky.t - t0;
        o.result = fit.ok;
        o.confident = fit.ok;
        o.sigma = fit.ok ? fit.sigma : -1;
        o.pos = d.move ? d.target : start;
        o.err = fit.ok ? fit.vertex - sky.Focus() : 0;
        const double landed = sky.Land((int)std::lround(o.pos));
        t.Add(o, 0.5 * sky.zoneTrue, sky.zoneTrue, landed - sky.Focus());
    }
}

// Rows run in parallel, each with its own generator from the same seed,
// so a row's figures do not depend on which other rows run.
struct Row {
    Settings st;
    Tally t;
    int refine = 0;            // 0 the sweep; else REFINE with this many batches
    int each = 2;
    bool asym = false;
};
static void RunRows(std::vector<Row>& rows, unsigned seed, int trials) {
    std::vector<std::thread> th;
    for (Row& r : rows)
        th.emplace_back([&r, seed, trials] {
            r.t.name = r.st.name;
            if (r.refine > 0) RunRefineMc(seed + 1, trials, r.refine, r.t, r.each, r.asym, r.st.cam);
            else RunSweep(seed, trials, r.st, r.t);
        });
    for (auto& t : th) t.join();
    for (Row& r : rows) r.t.Print();
}

int main() {
    unsigned seed = 20261213u;
    int trials = 600;
    if (const char* s = std::getenv("AF_MC_SEED")) seed = (unsigned)std::strtoul(s, nullptr, 10);
    if (const char* s = std::getenv("AF_MC_TRIALS")) trials = (std::max)(50, std::atoi(s));
    std::printf("af_monte_carlo: %d trials a row, seed %u\n", trials, seed);
    std::printf("  camera %.0f fps, %.1f ms exposures, %.1f scores a second (render tick %s)\n",
                g_cam.fps, 1000.0 * g_cam.expS, g_cam.ScoresPerSecond(),
                g_cam.cap > 0 ? "33 ms" : "off: every frame");
    std::printf("  success = ended within half a focus zone (about 33 steps) of true focus\n");
    std::printf("  coverage = runs whose true error lies within 1 and 2 of the reported sigma;\n"
                "  k68, k95 = the multiple of sigma that holds 68%% and 95%% of them (1.00 and 1.96 if honest)\n");

    Settings oldS;  oldS.name = "OLD sweep fine pass";
    Settings capO = oldS; capO.name = "OLD fit, span capped";  capO.zoneCap = true;
    Settings newS;  newS.name = "NEW sweep fine pass"; newS.batches = 4; newS.gapS = 0.25; newS.zoneCap = true; newS.newFit = true;
    Settings p198 = newS; p198.name = "198 fit (1/score), capped"; p198.fitMode = 1;
    Settings newB = newS; newB.name = "NEW, one burst"; newB.batches = 1;
    Settings newG = newS; newG.name = "NEW, batches 1 s apart"; newG.gapS = 1.0;
    Settings newM = newS; newM.name = "NEW, median score"; newM.percentile = 0.5f;
    Settings new9 = newS; new9.name = "NEW, 9 points"; new9.points = 9;

    std::vector<Row> rows;
    for (const Settings* s : {&oldS, &capO, &p198, &newS, &newB, &newG, &newM, &new9}) { Row r; r.st = *s; rows.push_back(r); }
    { Row r; r.st.name = "REFINE, one burst"; r.refine = 1; rows.push_back(r); }
    { Row r; r.st.name = "REFINE, 4 batches"; r.refine = 4; rows.push_back(r); }
    { Row r; r.st.name = "REFINE, 7 probes, asym fit"; r.refine = 1; r.each = 3; r.asym = true; rows.push_back(r); }
    if (std::getenv("AF_MC_QUICK")) {   // only the NEW pass, for experiments
        std::vector<Row> q; Row r; r.st = newS;
        if (const char* d = std::getenv("AF_MC_DUMP")) r.st.dump = std::fopen(d, "w");
        q.push_back(r);
        Row b; b.st = newB; q.push_back(b);
        RunRows(q, seed, trials);
        if (q[0].st.dump) std::fclose(q[0].st.dump);
        return 0;
    }
    RunRows(rows, seed, trials);

    // The frame rate. The camera's rate decides how many frames there are;
    // the 33 ms render tick decides how many are scored. Every case is the
    // NEW pass (4 batches 0.25 s apart) unless named otherwise.
    std::printf("frame rate (NEW pass unless named):\n");
    const Camera roi    = MakeCamera(215.0, 3.3, 30.0, "215 fps ROI, 3.3 ms, scored on the 33 ms tick");
    const Camera roiAll = MakeCamera(215.0, 3.3, 0.0,  "215 fps ROI, every frame scored");
    const Camera full   = MakeCamera(20.0, 50.0, 30.0, "20 fps full frame, 50 ms");
    std::vector<Row> fr;
    { Row r; r.st = newS; r.st.cam = roi; r.st.name = "215 fps ROI, tick (the app)"; fr.push_back(r); }
    { Row r; r.st = newS; r.st.cam = roiAll; r.st.name = "215 fps, all frames, 20 a pt"; fr.push_back(r); }
    { Row r; r.st = newS; r.st.cam = roiAll; r.st.framesPerPoint = 144; r.st.name = "215 fps, all frames, 144 a pt"; fr.push_back(r); }
    { Row r; r.st = newS; r.st.cam = full; r.st.name = "20 fps full frame, 50 ms"; fr.push_back(r); }
    Camera fullRep = full; fullRep.repeats = true;
    { Row r; r.st = newS; r.st.cam = fullRep; r.st.name = "20 fps, frames scored twice"; fr.push_back(r); }
    { Row r; r.st = oldS; r.st.cam = full; r.st.name = "OLD at 20 fps full frame"; fr.push_back(r); }
    if (!std::getenv("AF_MC_QUICK")) RunRows(fr, seed, trials);

    // AF_MC_EXPERIMENT=spacing: the batches' spacing and count at each rate.
    if (const char* e = std::getenv("AF_MC_EXPERIMENT"); e && std::string(e).find("spacing") != std::string::npos) {
        std::printf("batch spacing (NEW pass, 20 frames a point):\n");
        std::vector<Row> sp;
        for (const Camera* c : {&roi, &full})
            for (double gap : {0.0, 0.1, 0.25, 0.5, 1.0})
                for (int b : {2, 4}) {
                    Row r; r.st = newS; r.st.cam = *c; r.st.gapS = gap; r.st.batches = b;
                    static char names[64][64]; static int ni = 0;
                    std::snprintf(names[ni], 64, "%s, %d x %.2f s", c == &roi ? "215 ROI" : "20 full", b, gap);
                    r.st.name = names[ni++];
                    sp.push_back(r);
                }
        RunRows(sp, seed, trials);
    }

    std::printf("gates (2026-12-13):\n");
    Tally& O = rows[0].t; Tally& Nw = rows[3].t;
    Check(Nw.success >= O.success, "the new fine pass succeeds at least as often as the old");
    Check(Nw.Pct(0.95) <= O.Pct(0.95), "its 95th-percentile error is no worse");
    Check(Nw.falseSuccess * 100 <= 10 * (std::max)(1, Nw.claims), "under 10% of its confident claims are more than half a zone off");
    Check(Nw.in2 * 100 >= 3 * O.in2 * 100 / (std::max)(1, O.withBar) * (std::max)(1, Nw.withBar) / 100,
          "its error bar covers the true error 2 sigma at least three times as often as the old bootstrap bar");
    std::printf("gates (2026-12-14, the bar's coverage, FocusFineFit.h point 5):\n");
    Check(Nw.Cov(Nw.in1, Nw.withBar) >= 63.0 && Nw.Cov(Nw.in1, Nw.withBar) <= 74.0,
          "its 68% bar holds the true error in 63 to 74% of runs");
    Check(Nw.Cov(Nw.in95, Nw.with95) >= 92.0, "its 95% bar in at least 92%");
    // The other frame rates get a wider band: 600 runs a row carry about
    // 1.9 points of noise at 68%, and the draws differ by compiler (MSVC's
    // normal distribution is not libstdc++'s: the Windows build read 63.6 to
    // 66.8% on these rows on 2026-12-14, Linux 68.6 to 73.5%).
    for (const Row& r : fr)
        if (r.st.newFit && !r.st.cam.repeats)
            Check(r.t.Cov(r.t.in1, r.t.withBar) >= 60.0 && r.t.Cov(r.t.in1, r.t.withBar) <= 77.0 &&
                  r.t.Cov(r.t.in95, r.t.with95) >= 90.0,
                  (std::string("and at ") + r.st.name + " too, 60 to 77% and at least 90%").c_str());
    std::printf("af_monte_carlo: %s (%d failure%s)\n", g_fail ? "FAILED" : "all passed", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
