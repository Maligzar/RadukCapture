// ============================================================
//  Phase 213.0: the object panel's rotating facts
//
//  What is checked, in the order a stranger at the screen depends on it:
//
//   1. The facts are the knowledge base's own words, cut at sentences, and
//      the wrong articles in it (disambiguation pages, namesakes) never
//      reach the screen.
//   2. The no-invention check: a line the AI writes passes only if every
//      number, content word and negation in it is in its source, in the
//      source's order. Each way a 3B model is known to drift is tried.
//   3. The deck and the queue: no fact twice until all have been shown,
//      three ready ahead, a new one asked for only after a rotation takes
//      one, a new target up at once verbatim, and nothing ever waits.
//   4. The owner's history, counted as the SER record counts.
//   5. The worker: a checked line is used, a refused one goes up verbatim,
//      a dead model backs off, a recording cancels a request in flight.
//
//  No Windows, no SQLite, no network: everything runs on the bench.
// ============================================================

#include "core/FactWorker.h"
#include "core/ObjectFacts.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core::objectfacts;

static int g_fail = 0;
static int g_pass = 0;

static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(),
                detail.empty() ? "" : "  -- ", detail.c_str());
    if (ok) ++g_pass; else ++g_fail;
}

// object_knowledge.db, narratives and imaging_notes for Jupiter, as stored
// (the non-breaking spaces included).
static const char* kJupSummary =
    "Jupiter is the fifth planet from the Sun, and the largest in the Solar System. It is a gas "
    "giant with a mass nearly 2.5 times that of all the other planets in the Solar System combined "
    "and slightly less than one-thousandth the mass of the Sun. Its diameter is 11 times that of "
    "Earth and a tenth that of the Sun. Jupiter orbits the Sun at a distance of 5.20\xc2\xa0" "AU "
    "(778.5\xc2\xa0Gm), with an orbital period of 11.86\xc2\xa0years. It is the third-brightest "
    "natural object in the Earth's night sky, after the Moon and Venus, and has been observed since "
    "prehistoric times. Its name derives from that of Jupiter, the chief deity of ancient Roman religion.";
static const char* kJupDiscovery =
    "Known since antiquity. Galilean moons 1610. Voyager 1/2 flybys 1979. Juno orbiter 2016-present.";
static const char* kJupMyth =
    "King of the Roman gods (Greek: Zeus). Largest planet, befitting its royal status. Great Red "
    "Spot observed since 1830s (possibly since 1665). Galilean moons (Io, Europa, Ganymede, "
    "Callisto) discovered by Galileo 1610 \xe2\x80\x94 first proof that not everything orbits Earth.";
static const char* kJupImaging =
    "Best planetary target. Use R, G, B filters for atmospheric belt detail. IR742 cuts through "
    "seeing turbulence \xe2\x80\x94 try IR-pass captures. Record 3000+ frames, stack top 20% in AutoStakkert.";

static std::vector<Fact> MakeFacts(int n) {
    std::vector<Fact> f;
    for (int i = 0; i < n; ++i) f.push_back({ 0, "Fact number " + std::to_string(i) + " is true.", FactKind::Knowledge });
    return f;
}

// ── 1. Facts from the knowledge base ─────────────────────────────
static void TestKnowledge() {
    std::printf("\n1. The knowledge base's own words\n");
    const auto s = SplitSentences(kJupSummary);
    Check(s.size() == 6, "Jupiter's summary is six sentences", std::to_string(s.size()));
    Check(s.size() > 3 && s[3].find("5.20 AU (778.5 Gm)") != std::string::npos,
          "a decimal point is not a sentence end, and the no-break spaces are spaces");
    const auto a = SplitSentences("Discovered by J. Herschel in 1781. It is approx. 4 AU away. Next one.");
    Check(a.size() == 3 && a[0] == "Discovered by J. Herschel in 1781.",
          "an initial and an abbreviation do not end a sentence", std::to_string(a.size()));

    const auto d = ChunkField(kJupDiscovery);
    Check(d.size() == 1, "the discovery fragments join into one fact (none says enough alone)",
          std::to_string(d.size()));

    KnowledgeText k{ kJupSummary, kJupDiscovery, kJupMyth, kJupImaging };
    const auto facts = KnowledgeFacts(k);
    Check(facts.size() == 13, "Jupiter gives 13 facts", std::to_string(facts.size()));
    bool allSourced = true;
    const std::string all = NormaliseSpaces(std::string(kJupSummary) + " " + kJupDiscovery + " " +
                                            kJupMyth + " " + kJupImaging);
    for (const auto& f : facts)
        if (all.find(f.text) == std::string::npos) allSourced = false;
    Check(allSourced, "every fact is a verbatim run of the database's text");
    std::set<uint32_t> ids;
    for (const auto& f : facts) ids.insert(f.id);
    Check(ids.size() == facts.size(), "every fact has its own id");

    // The wrong articles, both kinds seen in the real database.
    KnowledgeText dis{ "M103 or M-103 may refer to:M103 heavy tank, an American heavy tank M103, a bus route", "", "", "" };
    Check(KnowledgeFacts(dis).empty(), "a disambiguation page is not a fact");
    KnowledgeText ain{ "Ain is a French department in the Auvergne-Rhone-Alpes region, Eastern France. Named after the Ain river.", "",
                       "", "" };
    Check(KnowledgeFacts(ain).empty(), "a namesake's article (the star Ain: a French department) is not a fact");
    KnowledgeText sarin{ "Sarin is an extremely toxic organophosphorus compound that has been often used as a chemical weapon.",
                         "", "Named by the IAU for a river in Sumatra, the story goes, long ago.", "" };
    const auto sf = KnowledgeFacts(sarin);
    Check(sf.size() == 1 && sf[0].text.find("IAU") != std::string::npos,
          "the hand-written fields are kept when the summary is refused");
    KnowledgeText real{ "Vega is the brightest star in the northern constellation of Lyra.", "", "", "" };
    Check(KnowledgeFacts(real).size() == 1, "a summary about the sky is kept");
}

// ── 2. The check ──────────────────────────────────────────────────
static void TestCheck() {
    std::printf("\n2. Nothing made up\n");
    const std::string src1 = "Its diameter is 11 times that of Earth and a tenth that of the Sun.";
    const std::vector<std::string> jup = { "Jupiter" };
    auto pass = [&](const std::string& line, const std::string& src, const char* what) {
        const auto v = GroundedIn(line, src, jup);
        Check(v.ok, what, v.ok ? line : v.why);
    };
    auto fail = [&](const std::string& line, const std::string& src, const char* what) {
        const auto v = GroundedIn(line, src, jup);
        Check(!v.ok, what, v.ok ? "passed: " + line : v.why);
    };

    pass(src1, src1, "the source itself passes");
    pass("Jupiter's diameter is 11 times Earth's, and a tenth of the Sun's.", src1,
         "a rewording with the target's name for \"Its\" passes");
    pass("Jupiter's name derives from the chief deity of ancient Roman religion.",
         "Its name derives from that of Jupiter, the chief deity of ancient Roman religion.",
         "a shortened sentence in the source's order passes");
    pass("The Great Red Spot has been observed since the 1830s, possibly since 1665.",
         "Great Red Spot observed since 1830s (possibly since 1665).",
         "function words may be added");

    fail("Jupiter's diameter is 12 times that of Earth.", src1, "a changed number is refused");
    fail("Jupiter's diameter is 11 times that of Earth, and it spins in 10 hours.", src1,
         "an added number is refused");
    fail("Jupiter's diameter is a tenth of the Sun's and 11 times Earth's, and it is shrinking.", src1,
         "an added claim word is refused");
    fail("Its diameter is eleven times that of Earth.", src1,
         "a number spelled out is refused (it is not the source's number)");
    fail("The Great Red Spot has been shrinking for over a century and nobody knows why.",
         "Great Red Spot observed since 1830s (possibly since 1665).",
         "a true fact that is not in the source is still refused");
    fail("Huygens first saw the rings in 1610.",
         "Rings first seen by Galileo (confused as triple planet) 1610, correctly identified by Huygens 1655.",
         "source words in the wrong order (who did what) are refused");
    fail("Jupiter is the largest planet from the Sun.", "Jupiter is a large planet, fifth from the Sun.",
         "\"large\" does not vouch for \"largest\"");
    fail("Not everything orbits Earth.", "Everything orbits Earth.", "an added negation is refused");
    fail("Everything orbits Earth, Galileo proved.",
         "Discovered by Galileo 1610, first proof that not everything orbits Earth.",
         "a dropped negation is refused");
    fail("Here is a fun fact: Jupiter's diameter is 11 times that of Earth.", src1,
         "a chatty preamble is refused");
    std::string longLine = src1;
    for (int i = 0; i < 5; ++i) longLine += " Its diameter is 11 times that of Earth.";
    fail(longLine, src1, "a paragraph is refused");
    fail("Jupiter.", src1, "a line that says nothing is refused");
    pass("Its far side isn't visible from Earth.", "Its far side is not visible from Earth.", "a contraction counts as its negation");
}

// ── The request and the reply ────────────────────────────────────
static void TestProtocol() {
    std::printf("\n   The model's request and reply\n");
    const auto c1 = ParseChoice("2: Jupiter's diameter is 11 times Earth's.", 4);
    Check(c1.ok && c1.index == 1 && c1.line == "Jupiter's diameter is 11 times Earth's.", "\"2: ...\" is fact 2");
    const auto c2 = ParseChoice("**Fact 3.** \"A line.\"", 4);
    Check(c2.ok && c2.index == 2 && c2.line == "A line.", "markdown and quotes are taken off", c2.line);
    Check(!ParseChoice("7: out of range", 4).ok, "a number past the candidates is refused");
    Check(!ParseChoice("Jupiter is big.", 4).ok, "a reply with no number is refused");

    std::string content;
    const std::string body = "{\"model\":\"m\",\"message\":{\"role\":\"assistant\",\"content\":\"1: say \\\"hi\\\" \\u00e9\\n\"},\"done\":true}";
    Check(ReplyContent(body, content) && content == "1: say \"hi\" \xc3\xa9\n", "an Ollama reply's content is read, escapes and all");
    Check(!ReplyContent("{\"error\":\"model not found\"}", content), "an error reply has no content");

    std::vector<Fact> cands = { { 0, "A \"quoted\" fact.", FactKind::Knowledge } };
    const std::string req = RequestBody("llama3.2:3b", 2, "Jupiter", cands);
    Check(req.find("\"stream\":false") != std::string::npos && req.find("\"num_thread\":2") != std::string::npos &&
              req.find("A \\\"quoted\\\" fact.") != std::string::npos,
          "the request is one answer, capped threads, JSON-escaped");
}

// ── 3. The deck and the queue ────────────────────────────────────
static void TestRotation() {
    std::printf("\n3. The deck and the queue\n");
    // Verbatim only (the model off): every fact once per cycle, over many cycles.
    {
        FactRotation r;
        r.SetTarget("Jupiter", MakeFacts(7), 42);
        bool ok = true, boundary = true;
        uint32_t prev = r.Current().id;
        for (int cycle = 0; cycle < 20; ++cycle) {
            std::set<uint32_t> seen;
            seen.insert(r.Current().id);
            for (int i = 0; i < 6; ++i) {
                r.Advance();
                if (r.Current().id == prev) boundary = false;
                prev = r.Current().id;
                seen.insert(r.Current().id);
            }
            if (seen.size() != 7) ok = false;
            r.Advance();                      // first of the next cycle
            if (r.Current().id == prev) boundary = false;
            prev = r.Current().id;
        }
        Check(ok, "every 7 rotations show all 7 facts, 20 cycles running");
        Check(boundary, "never the same fact twice in a row, cycle boundaries included");
    }
    // With the queue: three ahead, refill only after a rotation takes one.
    {
        FactRotation r;
        const uint64_t g = r.SetTarget("Jupiter", MakeFacts(10), 7);
        Check(r.Current().kind == FactKind::Knowledge && !r.Current().worded && !r.Current().text.empty(),
              "a new target shows a knowledge-base fact at once, verbatim");
        std::vector<Fact> cands;
        int asked = 0;
        while (r.WantWording(cands)) {
            ++asked;
            Check(cands.size() <= kCandidates, "at most four candidates go to the model");
            std::vector<Fact> again;
            Check(!r.WantWording(again), "nothing more is asked while one request is out");
            r.Worded(g, cands[1].id, "Worded: " + cands[1].text, true);
        }
        Check(asked == 3 && r.Queued() == 3, "the queue fills to three", std::to_string(r.Queued()));
        Check(!r.WantWording(cands), "a full queue asks for nothing");
        r.Advance();
        Check(r.Current().worded && r.Queued() == 2, "a rotation shows a queued line at once");
        Check(r.WantWording(cands), "and only then is the next one asked for");
        // The model is slow: rotations go on without it.
        r.Advance(); r.Advance(); r.Advance();
        Check(!r.Current().text.empty() && !r.Current().worded,
              "an empty queue never stalls a rotation: the deck goes up verbatim");
        // The answer for a fact a rotation already took is dropped.
        uint32_t taken = r.Current().id;
        r.Worded(g, taken, "late", true);
        Check(r.Queued() == 0, "an answer for a fact already shown is not queued (no repeat)");
        // A target switch: queue gone, knowledge verbatim up, old answers ignored.
        Check(r.WantWording(cands), "a fresh request goes out");
        const uint64_t g2 = r.SetTarget("Saturn", MakeFacts(5), 9);
        r.Worded(g, cands[0].id, "a Jupiter line", true);
        Check(r.Queued() == 0 && !r.InFlight(), "a Jupiter answer arriving after the switch to Saturn is ignored");
        Check(!r.Current().text.empty() && !r.Current().worded && g2 != g,
              "Saturn's first fact is up at once, verbatim, while its queue refills");
    }
    // No repeats with the queue in play, across cycles.
    {
        FactRotation r;
        const uint64_t g = r.SetTarget("Jupiter", MakeFacts(9), 3);
        std::vector<uint32_t> shown{ r.Current().id };
        std::vector<Fact> cands;
        for (int i = 0; i < 9 * 6 - 1; ++i) {
            if (r.WantWording(cands)) r.Worded(g, cands[(size_t)(i % (int)cands.size())].id, "w", i % 3 != 0);
            r.Advance();
            shown.push_back(r.Current().id);
        }
        std::vector<int> count(9, 0);
        for (auto id : shown) count[id]++;
        bool even = true;
        for (int c : count) if (c < 5 || c > 7) even = false;
        bool noDouble = true;
        for (size_t i = 1; i < shown.size(); ++i) if (shown[i] == shown[i - 1]) noDouble = false;
        // Within any 9 in a row, no fact three times (once per cycle, and a
        // cycle boundary can bring one back at most once early).
        bool noTriple = true;
        for (size_t s0 = 0; s0 + 9 <= shown.size(); ++s0) {
            std::vector<int> c(9, 0);
            for (size_t k = s0; k < s0 + 9; ++k) if (++c[shown[k]] > 2) noTriple = false;
        }
        Check(even, "with the model choosing out of order, 54 rotations show each of 9 facts 6 times, give or take one");
        Check(noDouble && noTriple, "and never the same fact twice running");
    }
    // History arrives later and joins the deck; one fact only; none.
    {
        FactRotation r;
        const uint64_t g = r.SetTarget("Jupiter", MakeFacts(3), 5);
        r.AddFacts(g, { { 0, "This telescope has recorded Jupiter 52 times.", FactKind::History } });
        Check(r.FactCount() == 4, "the history facts join the deck");
        bool sawHistory = false;
        for (int i = 0; i < 4; ++i) { r.Advance(); if (r.Current().kind == FactKind::History) sawHistory = true; }
        Check(sawHistory, "and come round within one cycle");
        r.AddFacts(g + 7, MakeFacts(2));
        Check(r.FactCount() == 4, "facts for an old target are ignored");

        FactRotation one;
        one.SetTarget("Pluto", MakeFacts(1), 1);
        const std::string t = one.Current().text;
        one.Advance();
        Check(one.Current().text == t, "a single fact simply stays up");
        FactRotation none;
        none.SetTarget("NGC 9999", {}, 1);
        std::vector<Fact> c;
        Check(!none.Advance() && none.Current().kind == FactKind::None && !none.WantWording(c),
              "no facts: nothing shown, nothing asked");
        none.AddFacts(none.Generation(), { { 0, "This telescope has recorded NGC 9999 once.", FactKind::History } });
        Check(none.Current().kind == FactKind::History, "a target with only history shows it when it arrives");
    }
    // What a rotation costs.
    {
        FactRotation r;
        r.SetTarget("Jupiter", MakeFacts(20), 1);
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 100000; ++i) r.Advance();
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 100000.0;
        char b[64];
        std::snprintf(b, sizeof(b), "%.2f us per rotation", us);
        Check(us < 50.0, "a rotation is microseconds (it happens every 15 minutes)", b);
    }
}

// ── 4. The owner's history ───────────────────────────────────────
static void TestHistory() {
    std::printf("\n4. The owner's history with the target\n");
    // 2026-12-19 20:00 MST = 2026-12-20 03:00 UTC.
    const int64_t dec19evening = 1797735600000LL;     // 2026-12-20T03:00:00Z
    const int64_t dec20morning = dec19evening + 6LL * 3600 * 1000;   // 02:00 MST, same night
    const int64_t mar3 = 1772593200000LL;              // 2026-03-04T03:00:00Z = 3 March 20:00 MST
    std::string lastSql;
    RowsFn q = [&](const std::string& sql, Rows& out) {
        out.clear();
        lastSql += sql + "\n";
        if (sql.find("FROM run WHERE") != std::string::npos) {
            out.push_back({ std::to_string(mar3), "9000", "60" });
            out.push_back({ std::to_string(dec19evening), "12000", "120" });
            out.push_back({ std::to_string(dec20morning), "", "" });     // NULL frames and duration
            return true;
        }
        if (sql.find("FROM stack") != std::string::npos) { out.push_back({ "2" }); return true; }
        if (sql.find("FROM run_tag") != std::string::npos) { out.push_back({ "1" }); return true; }
        return false;
    };
    const auto h = ReadCaptureHistory(q, { "Jupiter" }, -420);
    Check(h.read && h.recordings == 3, "three light runs are three recordings");
    Check(h.nights == 2, "a 2 AM start belongs to the evening before (two nights, not three)",
          std::to_string(h.nights));
    Check(h.frames == 21000 && h.seconds == 180.0, "frames and time are summed, a NULL counting as nothing");
    Check(h.stacked == 2 && h.golden == 1, "stacked and golden counts are read");
    Check(lastSql.find("NOT IN ('dark','flat','bias')") != std::string::npos &&
              lastSql.find("lower(target) IN ('jupiter')") != std::string::npos,
          "the count leaves out calibration frames and matches the name in any case, as the SER record does");
    const auto f = HistoryFacts(h, "Jupiter", -420);
    Check(f.size() == 5, "five history sentences", std::to_string(f.size()));
    if (f.size() == 5) {
        Check(f[0].text == "This telescope has recorded Jupiter 3 times, on 2 different nights.", "count", f[0].text);
        Check(f[1].text == "Its first recording of Jupiter was made on the night of 3 March 2026, and the latest on the night of 19 December 2026.",
              "first and latest, by the night (a 2 AM start is the evening before)", f[1].text);
        Check(f[2].text == "Its recordings of Jupiter hold 21,000 frames, 3 minutes of video.", "frames and time", f[2].text);
        Check(f[3].kind == FactKind::History && f[3].text.find("2 of its recordings") == 0, "stacked", f[3].text);
    }
    bool selfOk = true;
    for (const auto& x : f) if (!GroundedIn(x.text, x.text, { "Jupiter" }).ok) selfOk = false;
    Check(selfOk, "each history sentence can be reworded under the same check");
    CaptureHistory none;
    none.read = true;
    Check(HistoryFacts(none, "Uranus", -420).empty(), "never recorded: nothing is said (not \"0 times\")");
    Check(HistoryFacts(CaptureHistory{}, "Uranus", -420).empty(), "no database: nothing is said");
    Check(Grouped(1934220) == "1,934,220" && Grouped(999) == "999", "thousands separators");
    Check(LocalDate(dec19evening, -420) == "19 December 2026", "a date in local time");
    Check(RunFilter({ "O'Brien" }, "").find("'o''brien'") != std::string::npos, "a quote in a name cannot break the SQL");
}

// ── 5. The worker ────────────────────────────────────────────────
static std::string OllamaReply(const std::string& content) {
    return "{\"model\":\"llama3.2:3b\",\"message\":{\"role\":\"assistant\",\"content\":\"" + JsonEscape(content) +
           "\"},\"done\":true}";
}

static bool WaitResult(FactWorker& w, FactWorker::Result& r, int ms = 3000) {
    for (int i = 0; i < ms / 5; ++i) {
        if (w.Poll(r)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

static void TestWorker() {
    std::printf("\n5. The worker\n");
    const std::vector<Fact> cands = {
        { 4, "Its diameter is 11 times that of Earth and a tenth that of the Sun.", FactKind::Knowledge },
        { 9, "Great Red Spot observed since 1830s (possibly since 1665).", FactKind::Knowledge },
    };
    std::atomic<int> calls{ 0 };
    std::string next;
    bool fail = false;
    FactWorker w;
    w.Start(
        [&](const std::string&, std::string& reply, std::string& why, const std::atomic<bool>&) {
            ++calls;
            if (fail) { why = "connection refused"; return false; }
            reply = OllamaReply(next);
            return true;
        },
        [] {},
        [](const std::vector<std::string>& names, const std::string& target) {
            return std::vector<Fact>{ { 0, "This telescope has recorded " + target + " " +
                                               std::to_string(names.size()) + " times.", FactKind::History } };
        });

    FactWorker::Result r;
    next = "2: The Great Red Spot has been observed since the 1830s, possibly since 1665.";
    w.PostWording(1, "Jupiter", cands, "llama3.2:3b", 2);
    Check(WaitResult(w, r) && r.worded && r.factId == 9 && r.line.find("1830s") != std::string::npos,
          "a checked line comes back worded, for the fact the model chose", r.why);

    next = "2: The Great Red Spot has been shrinking for over a century and nobody knows why.";
    w.PostWording(1, "Jupiter", cands, "llama3.2:3b", 2);
    Check(WaitResult(w, r) && !r.worded && r.factId == 9 && r.line == cands[1].text,
          "an invented line is refused and the chosen fact goes up word for word", r.why);

    next = "Sure! Jupiter is great.";
    w.PostWording(1, "Jupiter", cands, "llama3.2:3b", 2);
    Check(WaitResult(w, r) && !r.worded && r.factId == 4, "a reply naming no fact: the first goes up verbatim", r.why);

    w.PostHistory(2, { "Jupiter", "jupiter" }, "Jupiter");
    Check(WaitResult(w, r) && r.history && r.gen == 2 && r.facts.size() == 1, "history is read on the worker");

    fail = true;
    w.SetBackoff(std::chrono::milliseconds(60000));
    w.PostWording(1, "Jupiter", cands, "llama3.2:3b", 2);
    Check(WaitResult(w, r) && !r.worded && r.line == cands[0].text, "a dead model: verbatim", r.why);
    const int before = calls.load();
    w.PostWording(1, "Jupiter", cands, "llama3.2:3b", 2);
    Check(WaitResult(w, r) && !r.worded && calls.load() == before,
          "and it is not asked again until the back-off ends", r.why);
    Check(w.Failed() == 1 && w.Refused() == 2 && w.Worded() == 1, "the counts the log reports");
    w.Stop();

    // A recording starts while the model is thinking.
    std::atomic<bool> inCall{ false }, release{ false };
    FactWorker w2;
    w2.Start(
        [&](const std::string&, std::string& reply, std::string&, const std::atomic<bool>& cancel) {
            inCall = true;
            while (!cancel.load() && !release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            reply = OllamaReply("1: Its diameter is 11 times that of Earth.");
            return !cancel.load();
        },
        [&] { release = true; }, {});
    w2.PostWording(5, "Jupiter", cands, "m", 2);
    w2.PostWording(5, "Jupiter", cands, "m", 2);    // queued behind it
    for (int i = 0; i < 400 && !inCall.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    Check(w2.WordingBusy(), "a request is in flight");
    const auto t0 = std::chrono::steady_clock::now();
    w2.CancelWording();
    FactWorker::Result a, b;
    const bool gotA = WaitResult(w2, a), gotB = WaitResult(w2, b);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Check(gotA && gotB && !a.worded && !b.worded && a.why.find("cancelled") != std::string::npos,
          "a recording cancels the request in flight and the one queued; both go up verbatim", a.why + " / " + b.why);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f ms", ms);
    Check(ms < 1000.0 && !w2.WordingBusy(), "promptly", buf);
    w2.Stop();
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("\n=== Object panel facts (phase 213.0) ===\n");
    TestKnowledge();
    TestCheck();
    TestProtocol();
    TestRotation();
    TestHistory();
    TestWorker();
    std::printf("\n=== %d passed, %d failed ===\n\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
