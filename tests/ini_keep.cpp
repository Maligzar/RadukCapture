// ini_keep: a hand edit of rig.ini is not overwritten (2026-12-06).
//
// The owner set AutorunSeeingPct=0 and AutorunRefocusEvery=0 while the app
// ran; the next RigConfig::Save put back 80 and 3, twice in one night.
// This plays a rig.ini as a map and Save's rule (core/IniKeep.h) on it.
#include "core/IniKeep.h"

#include <cstdio>
#include <map>
#include <string>

using raduk::core::IniKeep;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

// The file, and the app's Load and Save as RigConfig does them.
struct Rig {
    std::map<std::string, std::string> disk;
    std::map<std::string, std::string> mem;   // what the app holds
    IniKeep keep;
    std::string told;
    void Load() {
        for (const char* k : {"AutorunSeeingPct", "AutorunRefocusEvery", "AutorunRuns", "SiteLatDeg", "GoToRunsShown"}) {
            const auto it = disk.find(k);
            const bool present = it != disk.end() && !it->second.empty();
            keep.Loaded(k, present, present ? it->second : "");
            mem[k] = present ? it->second : "default";
        }
    }
    void Save() {
        for (const auto& kv : mem) {
            const auto it = disk.find(kv.first);
            const bool present = it != disk.end() && !it->second.empty();
            std::string why;
            if (!keep.MayWrite(kv.first, present, present ? it->second : "", &why)) {
                if (!why.empty()) told += why + "\n";
                continue;
            }
            disk[kv.first] = kv.second;
            keep.Wrote(kv.first, kv.second);
        }
    }
};

int main() {
    std::printf("A hand edit of rig.ini is not overwritten (2026-12-06)\n");
    {
        Rig r;
        r.disk = {{"AutorunSeeingPct", "80.000000"}, {"AutorunRefocusEvery", "3.000000"}, {"AutorunRuns", "10.000000"},
                  {"SiteLatDeg", "33.0"}};
        r.Load();
        // The owner edits while the app runs.
        r.disk["AutorunSeeingPct"] = "0";
        r.disk["AutorunRefocusEvery"] = " 0 ";
        // Something calls Save (a helper dismissed, a dialog closed).
        r.Save();
        Check(r.disk["AutorunSeeingPct"] == "0" && r.disk["AutorunRefocusEvery"] == " 0 ",
              "the night of 2026-12-06: both edits survive the save");
        Check(r.told.find("AutorunSeeingPct=0 was edited while the app ran: kept") != std::string::npos &&
              r.told.find("the app had 80.000000") != std::string::npos, "and the log says which, and what the app had");
        r.told.clear();
        r.Save();
        Check(r.disk["AutorunSeeingPct"] == "0" && r.told.empty(), "a second save: still kept, said only once");
        Check(r.disk.count("GoToRunsShown") && r.disk["GoToRunsShown"] == "default",
              "a key absent at start and still absent is written, as before");
        // The next start reads the edit.
        Rig next; next.disk = r.disk; next.Load();
        Check(next.mem["AutorunSeeingPct"] == "0", "the next start runs with the owner's value");
    }
    {
        Rig r;
        r.disk = {{"AutorunRuns", "10.000000"}};
        r.Load();
        r.mem["AutorunRuns"] = "25.000000";   // changed in the app
        r.Save();
        Check(r.disk["AutorunRuns"] == "25.000000", "a value changed in the app is still saved");
        r.mem["AutorunRuns"] = "30.000000";
        r.Save();
        Check(r.disk["AutorunRuns"] == "30.000000", "and again: its own write is not taken for a hand edit");
    }
    {
        Rig r;
        r.disk = {};
        r.Load();
        r.disk["AutorunSeeingPct"] = "0";   // a line added while it ran
        r.Save();
        Check(r.disk["AutorunSeeingPct"] == "0", "a line added by hand while it ran is kept");
    }
    {
        Rig r;
        r.disk = {{"AutorunRuns", "10.000000"}};
        r.Load();
        r.disk.erase("AutorunRuns");           // the line deleted by hand
        r.Save();
        Check(r.disk["AutorunRuns"] == "10.000000", "a line deleted by hand: the app's value goes back (no value to keep)");
    }
    {
        IniKeep k;
        Check(k.MayWrite("NeverRead", true, "x"), "a key the loader never read is written as before");
    }

    if (g_fail) { std::printf("ini_keep: %d FAILED\n", g_fail); return 1; }
    std::printf("ini_keep: all passed\n");
    return 0;
}
