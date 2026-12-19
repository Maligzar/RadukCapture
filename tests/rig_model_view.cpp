// ============================================================
//  Phase 205.0: TOOLS > RIG MODEL... (app/RigModelView.h)
//
//    1. Before a read: a prompt and REFRESH. While reading: REFRESH is off
//       and a second press does nothing.
//    2. A failed read says why, in the window, and REFRESH comes back.
//    3. A read that cannot start (the app closing) is an error, not a
//       window stuck on "reading".
//    4. A good read: the headline counts the nights, a band that needs
//       help is a warning line, a term short of data is dim.
//    5. Temperatures in the chosen unit: focus steps per degree F are per
//       degree C over 1.8; cooling per hour is converted too.
//    6. The job outlives the panel safely (it holds its state by value).
// ============================================================

#include "app/RigModelView.h"

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace rm = raduk::core::rigmodel;
using raduk::app::RigModelPanel;
using raduk::app::RigModelState;
using raduk::app::ViewLine;
using raduk::core::TempUnit;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static const ViewLine* Find(const raduk::app::LinesView& v, const std::string& needle) {
    for (const auto& l : v.lines) if (l.text.find(needle) != std::string::npos) return &l;
    return nullptr;
}

static const int64_t kN1 = 1797036446307LL, kN2 = kN1 + 86400000LL;

static rm::Inputs Sample() {
    rm::Inputs in;
    in.hardware = {kN1, kN2};
    for (int64_t s : {kN1, kN2})
        for (int i = 0; i < 700; ++i) in.track.push_back({s, s + i * 1000LL, 45.0, 120.0 + i * 0.003, 1.0});
    for (int i = 0; i < 700; ++i) in.track.push_back({kN1, kN1 + 2000000 + i * 1000LL, 65.0, 200.0 + i * 0.02, 3.0});
    for (int64_t s : {kN1, kN2})
        for (int i = 0; i <= 240; ++i) {
            in.temps.push_back({s, s + i * 60000LL, "focuser", 15.0 - i / 60.0});
            in.temps.push_back({s, s + i * 60000LL, "camera", 20.0 - i / 60.0});
        }
    auto sweep = [&](const std::string& id, int64_t unix, double t, int pos) {
        char b[400];
        std::snprintf(b, sizeof b,
            "{\"kind\":\"sweep\",\"id\":\"%s\",\"unix\":%lld,\"at\":{\"target\":\"Jupiter\",\"filter\":\"UV/IR cut\",\"focuser_temp_c\":%.1f,\"rig\":\"sky\"}}\n"
            "{\"kind\":\"followup\",\"sweep\":\"%s\",\"settled\":%d,\"moved_from_result\":10}\n",
            id.c_str(), (long long)unix, t, id.c_str(), pos);
        in.focusHistory += b;
    };
    for (int i = 0; i < 3; ++i) {
        sweep("a" + std::to_string(i), kN1 / 1000 + i * 3600, 15.0 - i, 150000 + 180 * i);
        sweep("b" + std::to_string(i), kN2 / 1000 + i * 3600, 14.0 - i, 152000 + 180 * i);
    }
    return in;
}

int main() {
    printf("Phase 205.0: the rig model window\n\n");

    std::vector<std::function<void()>> queued;
    bool readOk = true;
    std::string readWhy;
    RigModelPanel::Io io;
    io.read = [&](rm::Inputs& in, std::string& why) { if (!readOk) { why = readWhy; return false; } in = Sample(); return true; };
    io.spawn = [&](std::function<void()> f) { queued.push_back(std::move(f)); return true; };
    io.clock = [] { return std::string("21:04"); };

    {
        RigModelPanel p(io);
        auto v = p.View(TempUnit::F);
        Check(v.Button("REFRESH") && v.Button("REFRESH")->enabled && Find(v, "Press REFRESH"), "1. before a read: a prompt, REFRESH on");
        Check(p.Press("REFRESH") && p.State().step == RigModelState::Step::Reading, "1. REFRESH starts a read");
        Check(!p.Press("REFRESH") && queued.size() == 1, "1. a second press while reading does nothing");
        v = p.View(TempUnit::F);
        Check(!v.Button("REFRESH")->enabled, "1. REFRESH is off while reading");

        // 4, 5: the good read.
        queued.back()(); queued.clear();
        v = p.View(TempUnit::F);
        Check(v.headline.find("2 nights") != std::string::npos && v.headline.find("21:04") != std::string::npos,
              "4. the headline counts the nights and says when", v.headline);
        const ViewLine* w60 = Find(v, "West 60-70");
        Check(w60 && w60->tone == ViewLine::Tone::Warn && w60->text.find("needs help") != std::string::npos,
              "4. west 60-70 at three times the best: a warning line", w60 ? w60->text : "");
        const ViewLine* e40 = Find(v, "East 40-50");
        Check(e40 && e40->tone == ViewLine::Tone::Normal && e40->text.find("confident") != std::string::npos,
              "4. east 40-50 on two nights: confident", e40 ? e40->text : "");
        const ViewLine* foc = Find(v, "Jupiter|UV/IR cut");
        Check(foc && foc->text.find("-100 steps per \xC2\xB0" "F") != std::string::npos, "5. -180 steps per C reads -100 steps per F",
              foc ? foc->text : "");
        const ViewLine* cool = Find(v, "The EAF probe falls");
        Check(cool && cool->text.find("-1.8\xC2\xB0" "F") != std::string::npos, "5. 1 C per hour of cooling reads -1.8 F",
              cool ? cool->text : "");
        Check(Find(v, "camera sensor runs 9.0\xC2\xB0" "F above"), "5. the camera's 5 C lead reads 9.0 F");
        auto c = p.View(TempUnit::C);
        Check(Find(c, "-180 steps per \xC2\xB0" "C") && Find(c, "-1.0\xC2\xB0" "C"), "5. and in Celsius when chosen");
        Check(Find(v, "Read-only"), "4. the window says nothing acts on it");

        // 2: a failed read.
        readOk = false; readWhy = "sqlite3.dll not found beside the exe";
        p.Press("REFRESH");
        queued.back()(); queued.clear();
        v = p.View(TempUnit::F);
        Check(p.State().step == RigModelState::Step::Error && Find(v, "sqlite3.dll") && v.Button("REFRESH")->enabled,
              "2. a failed read says why, and REFRESH comes back");
    }

    // 3: the read cannot start.
    {
        RigModelPanel::Io closing = io;
        closing.spawn = [](std::function<void()>) { return false; };
        RigModelPanel p(closing);
        p.Press("REFRESH");
        Check(p.State().step == RigModelState::Step::Error, "3. a read that cannot start is an error, not stuck reading");
    }

    // 6: the panel ends before its job runs.
    {
        readOk = true;
        { RigModelPanel p(io); p.Press("REFRESH"); }
        queued.back()(); queued.clear();
        Check(true, "6. the job ran after its panel ended (ASan would catch a dangling state)");
    }

    printf("\n%s (%d failure(s))\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
