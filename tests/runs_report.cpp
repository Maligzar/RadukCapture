// runs_report: a problem report carries the whole RUNS night (2026-12-06).
//
// The 04:11 report that night held three and a half minutes of log, 39% of
// it [MOUNT-IO]; nine of its ten runs were not in it. This checks the three
// pieces that replace that: the sequence log, the per-run quality summary,
// and a tail without the mount's chatter.
#include "core/RunsReport.h"

#include <cstdio>
#include <string>

using namespace raduk::core::report;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what, got.size() < 120 ? got.c_str() : "");
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const std::string& w) { return s.find(w) != std::string::npos; }

// A night in the log's own words: two sequences, the second past midnight.
static std::string Night() {
    std::string L;
    auto ln = [&](const char* s) { L += s; L += "\r\n"; };
    ln("23:50:00.000 [FOCUS] backlash 200 steps, from the default 200, not measured");
    ln("23:50:00.100 Site: 33.1 N (a site line)");
    ln("23:50:01.000 [AUTORUN] start: 3 runs of 195 s, gap 15 s, focus every 1, floor 20 deg, seeing bar 0%");
    ln("23:50:01.010 [AUTORUN] run 1 of 3");
    ln("23:50:01.020 [RUNS] run 1 against the baseline: focus +0 steps, sharpness 100% of it, focuser +0.0 C");
    for (int i = 0; i < 20; ++i) {
        char b[160];
        std::snprintf(b, sizeof b, "23:50:%02d.000 [GUIDE] LOCKED err %.1f\" (1, 2 px)  axis err az 1 alt 1\"", 2 + i, 1.0 + 0.1 * i);
        ln(b);
        std::snprintf(b, sizeof b, "23:50:%02d.500 [MOUNT-IO] axis 0 move (P 3 6 0 45) acked in 35 ms", 2 + i);
        ln(b);
    }
    ln("23:50:30.000 [SEEING] planet: seeing about 3.00\" (r0 3.7 cm)");
    ln("23:53:15.000 [CAPTURE] This disk wrote 331 MB/s on this run (12.9 GB, busy time)");
    ln("23:53:16.000 [CaptureManager] Recording stopped: 41932 frames  0 drops  12284.8 MB  194.8s");
    ln("23:53:30.000 [AF] RUNS trim from pos=173521, baseline 173521: small steps only, exposure held");
    ln("23:53:50.000 [AF] SUCCESS trim: 173541 read 62.3 against 48.9 at 173521 (27.3% better, beyond the noise): moved +20");
    ln("23:53:51.000 [AUTORUN] run 2 of 3");
    ln("23:53:51.010 [RUNS] run 2 against the baseline: focus +20 steps, sharpness 104% of it");
    ln("23:56:40.000 [CaptureManager] Recording stopped: 41000 frames  12 drops  12000.0 MB  194.8s");
    ln("23:57:00.000 [AF] SUCCESS trim: 173521 read 60 against 55 at 173541 (9.0% better, beyond the noise): moved -20");
    ln("23:57:01.000 [AUTORUN] run 3 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits)");
    ln("00:00:01.000 [AUTORUN] run 3 of 3");
    ln("00:00:02.000 [GUIDE] ACQUIRING err 30\"");
    ln("00:03:20.000 [CaptureManager] Recording stopped: 41900 frames  0 drops  12280.0 MB  194.8s");
    ln("00:03:35.000 [AUTORUN] end: 3 of 3 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: done");
    ln("00:10:00.000 [AUTORUN] start: 100 runs of 195 s, gap 15 s, focus every 0, floor 20 deg, seeing bar 0%");
    ln("00:10:00.010 [AUTORUN] run 1 of 100");
    ln("00:13:15.000 [CaptureManager] Recording stopped: 41932 frames  0 drops  12284.8 MB  194.8s");
    ln("00:13:30.000 [AUTORUN] run 2 of 100");
    ln("00:14:00.000 [MOUNT] tracking command failed: no reply");
    return L;
}

int main() {
    std::printf("A report carries the whole RUNS night (2026-12-06)\n");
    const std::string log = Night();

    std::printf("\n1. The tail without the mount's chatter\n");
    {
        int removed = 0, dropped = 0;
        const std::string t = LogTailWithout(log, 4000, &removed, &dropped);
        Check(!Has(t, "[MOUNT-IO]") && dropped == 20, "no [MOUNT-IO] lines, and they are counted", std::to_string(dropped));
        Check(removed == 1 && !Has(t, "33.1 N"), "the site line is removed");
        const std::string t5 = LogTailWithout(log, 4);
        Check(Has(t5, "00:14:00") && !Has(t5, "00:10:00.000"), "it is still the last N lines");
    }

    std::printf("\n2. The sequence log: the whole session, the runs' lines only\n");
    {
        size_t kept = 0;
        const std::string s = SequenceLog(log, 60000, &kept);
        Check(Has(s, "23:50:01.000 [AUTORUN] start") && Has(s, "00:13:30.000 [AUTORUN] run 2 of 100"),
              "from the first sequence to the last line");
        Check(!Has(s, "[MOUNT-IO]") && Has(s, "[GUIDE] LOCKED"), "lock lines in, mount chatter out");
        Check(Has(s, "tracking command failed"), "a failure from anywhere is kept");
        Check(!Has(s, "33.1 N"), "no site");
        size_t k2 = 0;
        SequenceLog(log, 10, &k2);
        Check(k2 == 10, "capped at its last N lines", std::to_string(k2));
        // 2026-12-19: REFINE's probes and the keeper's looks are kept, so a
        // refusal can be read from the report (2026-12-17 had only the refusal).
        const std::string r = SequenceLog(
            "01:31:25.815 [REFINE] probe pos=153776 offset=-132 inward score=0.36100 spread=0.01 snr=9.0 weight=1 peak=255\n"
            "01:31:47.200 [REFINE] fit: no peak\n"
            "01:50:11.829 [KEEP] look pos=153908 score=0.36597 (100% of the baseline, noise 4%) peak=200 (1.00x)\n"
            "01:31:47.306 [FOCUSHIST] sweep 1797582707-153908 written (failed, 153908 -> 153908)\n"
            "01:31:48.000 [MOUNT-IO] e -> 1234,5678#\n");
        Check(Has(r, "[REFINE] probe pos=153776") && Has(r, "[REFINE] fit: no peak"), "REFINE's probe and fit lines are kept");
        Check(Has(r, "[KEEP] look") && Has(r, "[FOCUSHIST] sweep"), "the keeper's looks and the focus history are kept");
        Check(!Has(r, "[MOUNT-IO]"), "and the mount chatter is still left out");
    }

    std::printf("\n3. The quality summary\n");
    {
        const RunsNight n = ParseRuns(log);
        Check(n.runs.size() == 5 && n.starts.size() == 2 && n.ends.size() == 1, "5 runs, 2 sequences, 1 end",
              std::to_string(n.runs.size()));
        const RunRow& r1 = n.runs[0];
        Check(r1.frames == 41932 && r1.drops == 0 && r1.secs > 194.7 && r1.mbps == 331.0,
              "run 1: frames, drops, length, disk speed");
        Check(r1.guide.size() == 20 && std::abs(Percentile(r1.guide, 0.5) - 1.95) < 0.06, "run 1: 20 lock samples, median 1.95\"");
        Check(n.runs[1].drops == 12 && n.runs[1].focus == "+20" && n.runs[1].sharp == "104%", "run 2: 12 drops, +20, 104%");
        Check(Has(n.runs[1].before, "moved +20"), "run 2: the trim before it", n.runs[1].before);
        Check(n.runs[2].gapBefore > 200 && Has(n.runs[2].before, "waits for the seeing"),
              "run 3: past midnight, 201 s after run 2, and why", std::to_string((int)n.runs[2].gapBefore));
        Check(n.runs[2].notLocked == 1, "run 3: a guide line not LOCKED while recording");
        Check(n.runs[3].seq == 2 && n.runs[3].gapBefore < 0, "the second sequence starts afresh");
        Check(n.runs[4].gapBefore > 14 && n.runs[4].gapBefore < 16, "its run 2: the 15 s gap");

        const std::string q = RunsQuality(log);
        Check(Has(q, "## Sequence 1: 23:50:01") && Has(q, "## Sequence 2: 00:10:00"), "a table per sequence");
        Check(Has(q, "5 run(s) in 2 sequence(s)") && Has(q, "12 dropped"), "the totals");
        Check(Has(q, "Slow start: run 3 started 201 s after the last (") , "the slow start, with its reason");
        Check(Has(q, "Focus: 2 trim(s), 2 moved, +0 steps in all"), "the trims added up");
        Check(Has(q, "back and forth 1 time"), "a + then - is called out");
        Check(Has(q, "End: 00:03:35"), "the end line");
    }
    {
        Check(Has(RunsQuality("12:00:00.000 [GUIDE] LOCKED err 1.0\"\n"), "no runs to judge"), "no runs: says so");
    }

    std::printf("\n4. Which ranking files go in\n");
    {
        Check(NightRankingFile("autorun_20261206_041046.txt", "20261205", "20261206"), "this morning's");
        Check(NightRankingFile("autorun_20261205_233953.txt", "20261205", "20261206"), "last evening's");
        Check(!NightRankingFile("autorun_20261204_233953.txt", "20261205", "20261206"), "not an earlier night's");
        Check(!NightRankingFile("autorun_20261205.json", "20261205", "20261206"), "only the .txt");
    }

    if (g_fail) { std::printf("runs_report: %d FAILED\n", g_fail); return 1; }
    std::printf("runs_report: all passed\n");
    return 0;
}
