#pragma once
// ============================================================
//  ObjectFacts.h -- phase 214.0: one fact at a time on the object panel
//
//  The owner, 2026-12-20, on a call: the knowledge the object panel shows
//  should change "as often as we rotate the panels ... if somebody were to
//  be reading it, they would continue to get more information fed to
//  them". Every target, not just Jupiter. With it, the owner's own history
//  with the target ("how many times I have imaged it, the last time"), and
//  the local AI choosing and wording what comes up next -- with one hard
//  rule, in his words: "I don't want anything making anything up."
//
//  So this file holds four things, all plain C++ with no Windows in them,
//  so tests/object_facts.cpp can reach every one:
//
//   1. KnowledgeFacts: the knowledge base's own text (object_knowledge.db:
//      the summary, the discovery notes, the mythology, the imaging notes)
//      cut into facts of a sentence or two. Nothing is written here; every
//      fact is the database's words.
//
//   2. HistoryFacts: sentences built from telemetry.db's run table, counted
//      the way the SER record counts (one run row per recording; darks,
//      flats and bias frames are calibration, not sky, and are left out --
//      tools/telemetry_import.py hardware_nights and tools/ser_record.py).
//
//   3. GroundedIn: the check every line the AI writes has to pass before it
//      reaches the screen. A line fails unless (a) every number in it is a
//      number in its source, in the same order, (b) every content word in
//      it is a word of its source (or the target's own name), matched by
//      stem, and in the source's order, (c) it has exactly the source's
//      negations, and (d) it is a sentence, not a paragraph. A failed line
//      is never shown: the source text goes up instead, word for word.
//
//      What the check cannot do, said plainly: it is lexical. A line made
//      only of the source's own words, in the source's order, with its
//      numbers and negations intact, passes even if a 3B model managed to
//      make it mean something slightly different. The ordering rule is
//      what stops the common case ("Huygens saw the rings first", built
//      from a sentence that names Galileo first and Huygens later): the
//      words are all there but not in that order, so it is refused.
//
//   4. FactRotation: the deck and the queue. Facts are shuffled and none
//      comes round again until every one has been shown. Up to three lines
//      are made ready ahead of time; a rotation shows the next one at once
//      and only THEN is the next one asked for, so the panel never waits
//      on the model. A new target shows a knowledge-base fact verbatim
//      straight away while the queue refills for it. While nothing is
//      queued (the model is off, unreachable, or the camera is recording)
//      a rotation takes the next fact from the deck word for word.
//
//  The AI only ever sees one source passage per candidate and is asked
//  for a number and one sentence; core/FactWorder.h talks to it, off the
//  capture path, and never while a recording runs.
// ============================================================

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace raduk::core::objectfacts {

enum class FactKind { None = 0, Knowledge = 1, History = 2 };

struct Fact {
    uint32_t    id = 0;
    std::string text;
    FactKind    kind = FactKind::Knowledge;
};

// ── Text helpers ───────────────────────────────────────────────

// The database stores non-breaking spaces (UTF-8 C2 A0) inside figures:
// "5.20<nbsp>AU". On a screen they are spaces, and to the check they must
// split words exactly as a space would.
inline std::string NormaliseSpaces(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xA0) {
            o += ' ';
            ++i;
        } else if (c == '\n' || c == '\r' || c == '\t') {
            o += ' ';
        } else {
            o += (char)c;
        }
    }
    // Collapse runs and trim.
    std::string t;
    t.reserve(o.size());
    bool sp = true;
    for (char c : o) {
        if (c == ' ') { if (!sp) t += ' '; sp = true; }
        else { t += c; sp = false; }
    }
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
}

inline int WordCount(const std::string& s) {
    int n = 0;
    bool in = false;
    for (char c : s) {
        if (c == ' ') in = false;
        else if (!in) { in = true; ++n; }
    }
    return n;
}

inline std::string LowerAscii(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Words after which a full stop does not end a sentence.
inline bool IsAbbreviation(const std::string& word) {
    static const char* kAbbr[] = {
        "e.g", "i.e", "etc", "vs", "approx", "ca", "c", "st", "mt", "dr", "mr",
        "mrs", "ms", "jr", "sr", "no", "fig", "u.s", "u.k", "cf", "al", "ft",
        "km", "mi", "lb", "oz", nullptr };
    std::string w;
    for (char c : word) w += (char)std::tolower((unsigned char)c);
    while (!w.empty() && (w.back() == '.' )) w.pop_back();
    // Strip leading punctuation: "(approx."
    while (!w.empty() && !std::isalnum((unsigned char)w[0])) w.erase(w.begin());
    if (w.size() == 1 && std::isalpha((unsigned char)w[0])) return true;   // an initial: "J. Smith"
    for (int i = 0; kAbbr[i]; ++i) if (w == kAbbr[i]) return true;
    return false;
}

// Sentences, by ". " / "! " / "? " followed by a capital, a digit or a
// quote, not after an abbreviation or an initial.
inline std::vector<std::string> SplitSentences(const std::string& in) {
    const std::string s = NormaliseSpaces(in);
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c != '.' && c != '!' && c != '?') continue;
        // Close quotes and brackets belong to the sentence they end.
        size_t end = i + 1;
        while (end < s.size() && (s[end] == '"' || s[end] == ')' || s[end] == '\'')) ++end;
        if (end >= s.size()) break;
        if (s[end] != ' ') continue;
        size_t next = end;
        while (next < s.size() && s[next] == ' ') ++next;
        if (next >= s.size()) break;
        const unsigned char n = (unsigned char)s[next];
        if (!(std::isupper(n) || std::isdigit(n) || n == '"' || n == '(')) continue;
        if (c == '.') {
            // The word the full stop ends.
            size_t ws = i;
            while (ws > start && s[ws - 1] != ' ') --ws;
            if (IsAbbreviation(s.substr(ws, i - ws + 1))) continue;
        }
        out.push_back(s.substr(start, end - start));
        start = next;
        i = next - 1;
    }
    if (start < s.size()) {
        std::string tail = s.substr(start);
        while (!tail.empty() && tail.back() == ' ') tail.pop_back();
        if (!tail.empty()) out.push_back(tail);
    }
    return out;
}

// One field's facts: whole sentences, gathered until a fact has at least
// kMinWords words. The discovery notes are written as fragments ("Galilean
// moons 1610. Voyager 1/2 flybys 1979.") and one of those alone says too
// little to a stranger; a short tail joins the fact before it.
constexpr int kMinWords = 8;

inline std::vector<std::string> ChunkField(const std::string& field) {
    std::vector<std::string> out;
    std::string cur;
    for (const auto& sent : SplitSentences(field)) {
        cur = cur.empty() ? sent : cur + " " + sent;
        if (WordCount(cur) >= kMinWords) { out.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) {
        if (!out.empty() && WordCount(cur) < kMinWords) out.back() += " " + cur;
        else out.push_back(cur);
    }
    return out;
}

// The knowledge base's facts for one object. Fields in the database's own
// order of importance; the deck shuffles them anyway.
struct KnowledgeText {
    std::string summary;        // narratives.summary (or full_text, if longer)
    std::string discovery;      // narratives.discovery_notes
    std::string mythology;      // narratives.mythology
    std::string imaging;        // imaging_notes.imaging_notes
};

// The summaries were fetched from Wikipedia by name (tools/build_knowledge_db.py),
// and a name is not an object: 2026-12-20, 169 of the 701 summaries are the
// wrong article -- a disambiguation page ("M103 or M-103 may refer to: M103
// heavy tank, ..."), or a namesake: the star Ain gets the French department,
// Sarin the nerve agent, M109 the howitzer, NGC 4435 the human eye. Those
// were on the object panel's screen before this phase. A summary goes up
// only when it is not a disambiguation page and says something about the
// sky; the hand-written fields (discovery, mythology, imaging) are kept.
inline bool IsDisambiguation(const std::string& text) {
    std::string head = LowerAscii(text.substr(0, 160));
    return head.find("may refer to") != std::string::npos ||
           head.find("can refer to") != std::string::npos ||
           head.find("most commonly refers to") != std::string::npos ||
           head.find("most often refers to") != std::string::npos;
}

inline bool AboutTheSky(const std::string& text) {
    static const char* kStems[] = {
        "star", "stellar", "galax", "nebula", "cluster", "constellation", "planet",
        "magnitude", "light-year", "light year", "orbit", " sun", "moon", "sky", "telescop",
        "astronom", "spectral", "binary", "dwarf", "giant", "supernova", "messier",
        "ngc", "comet", "asteroid", "parsec", "luminos", "asterism", "variable",
        "celestial", "satellite", "zodiac", "ecliptic", "crater", "lunar", "solar", nullptr };
    const std::string l = " " + LowerAscii(text);
    for (int i = 0; kStems[i]; ++i) if (l.find(kStems[i]) != std::string::npos) return true;
    return false;
}

inline bool SummaryUsable(const std::string& summary) {
    return !summary.empty() && !IsDisambiguation(summary) && AboutTheSky(summary);
}

inline std::vector<Fact> KnowledgeFacts(const KnowledgeText& k) {
    std::vector<Fact> out;
    auto add = [&](const std::string& field) {
        for (auto& t : ChunkField(field)) {
            // The same sentence in two fields is one fact.
            bool dup = false;
            for (const auto& f : out) if (f.text == t) { dup = true; break; }
            if (!dup && WordCount(t) >= 3) out.push_back({ 0, t, FactKind::Knowledge });
        }
    };
    if (SummaryUsable(k.summary)) add(k.summary);
    add(k.discovery);
    add(k.mythology);
    add(k.imaging);
    for (size_t i = 0; i < out.size(); ++i) out[i].id = (uint32_t)i;
    return out;
}

// ── 2. The owner's history with the target ─────────────────────

using Rows   = std::vector<std::vector<std::string>>;
using RowsFn = std::function<bool(const std::string& sql, Rows& out)>;

struct CaptureHistory {
    bool    read = false;        // the query ran (false: no database)
    int     recordings = 0;      // run rows: one per SER
    int     nights = 0;          // evenings, local, a start before noon is the night before
    int64_t firstUtcMs = 0, lastUtcMs = 0;
    int64_t frames = 0;
    double  seconds = 0.0;
    int     stacked = 0;         // recordings with a stack linked (stack table)
    int     golden = 0;          // recordings tagged golden (run_tag)
};

inline std::string SqlQuote(const std::string& s) {
    std::string o = "'";
    for (char c : s) { if (c == '\'') o += "''"; else o += c; }
    return o + "'";
}

// The WHERE clause every count shares: the target by any of its names,
// light frames only. "COALESCE(frame_type, 'light')": a run with no type
// recorded is a light run, as hardware_nights counts it.
inline std::string RunFilter(const std::vector<std::string>& names, const char* alias) {
    std::string in;
    for (const auto& n : names) {
        if (n.empty()) continue;
        if (!in.empty()) in += ",";
        in += SqlQuote(LowerAscii(n));
    }
    if (in.empty()) in = "''";
    const std::string a = alias;
    return "lower(" + a + "target) IN (" + in + ") AND lower(COALESCE(" + a +
           "frame_type, 'light')) NOT IN ('dark','flat','bias')";
}

inline int64_t ToI64(const std::string& s) {
    try { return s.empty() ? 0 : (int64_t)std::stoll(s); } catch (...) { return 0; }
}
inline double ToD(const std::string& s) {
    try { return s.empty() ? 0.0 : std::stod(s); } catch (...) { return 0.0; }
}

// The evening a start belongs to, as a day number: local time, and a start
// before noon counts as the night before (hardware_nights' rule).
inline int64_t NightOf(int64_t utcMs, int utcOffsetMin) {
    const int64_t localMs = utcMs + (int64_t)utcOffsetMin * 60000 - 12LL * 3600 * 1000;
    int64_t day = localMs / 86400000;
    if (localMs < 0 && localMs % 86400000 != 0) --day;
    return day;
}

inline CaptureHistory ReadCaptureHistory(const RowsFn& q, const std::vector<std::string>& names,
                                         int utcOffsetMin) {
    CaptureHistory h;
    if (!q) return h;
    Rows rows;
    if (!q("SELECT start_utc_ms, COALESCE(frames,0), COALESCE(duration_s,0) FROM run WHERE " +
           RunFilter(names, "") + ";", rows))
        return h;
    h.read = true;
    std::vector<int64_t> nights;
    for (const auto& r : rows) {
        if (r.size() < 3) continue;
        ++h.recordings;
        const int64_t t = ToI64(r[0]);
        if (t > 0) {
            if (h.firstUtcMs == 0 || t < h.firstUtcMs) h.firstUtcMs = t;
            if (t > h.lastUtcMs) h.lastUtcMs = t;
            nights.push_back(NightOf(t, utcOffsetMin));
        }
        h.frames  += ToI64(r[1]);
        h.seconds += ToD(r[2]);
    }
    std::sort(nights.begin(), nights.end());
    h.nights = (int)(std::unique(nights.begin(), nights.end()) - nights.begin());

    Rows s;
    if (q("SELECT COUNT(DISTINCT s.run_file) FROM stack s JOIN run r ON r.file = s.run_file WHERE " +
          RunFilter(names, "r.") + ";", s) && !s.empty() && !s[0].empty())
        h.stacked = (int)ToI64(s[0][0]);
    Rows g;
    if (q("SELECT COUNT(DISTINCT t.run_file) FROM run_tag t JOIN run r ON r.file = t.run_file "
          "WHERE t.tag = 'golden' AND " + RunFilter(names, "r.") + ";", g) && !g.empty() && !g[0].empty())
        h.golden = (int)ToI64(g[0][0]);
    return h;
}

// "1,934,220". Thousands separators, because a stranger reads the number.
inline std::string Grouped(int64_t v) {
    std::string d = std::to_string(v < 0 ? -v : v);
    std::string o;
    int k = 0;
    for (int i = (int)d.size() - 1; i >= 0; --i) {
        o.insert(o.begin(), d[(size_t)i]);
        if (++k % 3 == 0 && i > 0) o.insert(o.begin(), ',');
    }
    return v < 0 ? "-" + o : o;
}

// "19 December 2026", in local time.
inline std::string LocalDate(int64_t utcMs, int utcOffsetMin) {
    static const char* kMonth[] = { "January", "February", "March", "April", "May", "June", "July",
                                    "August", "September", "October", "November", "December" };
    int64_t days = (utcMs + (int64_t)utcOffsetMin * 60000) / 86400000;
    if (utcMs + (int64_t)utcOffsetMin * 60000 < 0) --days;
    // Civil from days (Howard Hinnant's algorithm).
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = (unsigned)(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t  y   = (int64_t)yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp  = (5 * doy + 2) / 153;
    const unsigned d   = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m   = mp < 10 ? mp + 3 : mp - 9;
    char b[64];
    std::snprintf(b, sizeof(b), "%u %s %lld", d, kMonth[m - 1], (long long)(y + (m <= 2 ? 1 : 0)));
    return b;
}

// The evening a recording belongs to, as a date: a 2 AM start is the night
// of the day before, which is how anyone at the telescope would say it.
inline std::string NightDate(int64_t utcMs, int utcOffsetMin) {
    return LocalDate(utcMs - 12LL * 3600 * 1000, utcOffsetMin);
}

// The sentences. Each is its own fact, so they rotate with the rest. A
// figure that is zero is not said: "0 have been stacked" is true and dull.
// "This telescope", not the owner's name: it goes on a screen strangers
// read.
inline std::vector<Fact> HistoryFacts(const CaptureHistory& h, const std::string& target,
                                      int utcOffsetMin) {
    std::vector<Fact> out;
    if (!h.read || h.recordings <= 0 || target.empty()) return out;
    auto add = [&](const std::string& t) { out.push_back({ 0, t, FactKind::History }); };
    char b[320];
    if (h.recordings == 1)
        std::snprintf(b, sizeof(b), "This telescope has recorded %s once.", target.c_str());
    else if (h.nights <= 1)
        std::snprintf(b, sizeof(b), "This telescope has recorded %s %s times, all on one night.",
                      target.c_str(), Grouped(h.recordings).c_str());
    else
        std::snprintf(b, sizeof(b), "This telescope has recorded %s %s times, on %s different nights.",
                      target.c_str(), Grouped(h.recordings).c_str(), Grouped(h.nights).c_str());
    add(b);
    if (h.firstUtcMs > 0) {
        if (h.recordings == 1)
            std::snprintf(b, sizeof(b), "Its recording of %s was made on the night of %s.",
                          target.c_str(), NightDate(h.firstUtcMs, utcOffsetMin).c_str());
        else if (NightOf(h.firstUtcMs, utcOffsetMin) == NightOf(h.lastUtcMs, utcOffsetMin))
            std::snprintf(b, sizeof(b), "Its recordings of %s were all made on the night of %s.",
                          target.c_str(), NightDate(h.firstUtcMs, utcOffsetMin).c_str());
        else
            std::snprintf(b, sizeof(b), "Its first recording of %s was made on the night of %s, and the latest on the night of %s.",
                          target.c_str(), NightDate(h.firstUtcMs, utcOffsetMin).c_str(),
                          NightDate(h.lastUtcMs, utcOffsetMin).c_str());
        add(b);
    }
    if (h.frames > 0) {
        const double hours = h.seconds / 3600.0;
        if (hours >= 0.1)
            std::snprintf(b, sizeof(b), "Its recordings of %s hold %s frames, %.1f hours of video.",
                          target.c_str(), Grouped(h.frames).c_str(), hours);
        else if (h.seconds >= 1.0)
            std::snprintf(b, sizeof(b), "Its recordings of %s hold %s frames, %.0f minutes of video.",
                          target.c_str(), Grouped(h.frames).c_str(), h.seconds / 60.0);
        else
            std::snprintf(b, sizeof(b), "Its recordings of %s hold %s frames.",
                          target.c_str(), Grouped(h.frames).c_str());
        add(b);
    }
    if (h.stacked > 0) {
        std::snprintf(b, sizeof(b), h.stacked == 1
                          ? "%s of its recordings of %s has been stacked into a finished image."
                          : "%s of its recordings of %s have been stacked into finished images.",
                      Grouped(h.stacked).c_str(), target.c_str());
        add(b);
    }
    if (h.golden > 0) {
        std::snprintf(b, sizeof(b), h.golden == 1
                          ? "%s of its recordings of %s is kept as a golden recording, a moment worth keeping whole."
                          : "%s of its recordings of %s are kept as golden recordings, moments worth keeping whole.",
                      Grouped(h.golden).c_str(), target.c_str());
        add(b);
    }
    return out;
}

// ── 3. The check ───────────────────────────────────────────────

struct Token {
    std::string text;   // lower case; a number with its separators removed
    bool number = false;
};

// Words and numbers. "n't" is "not", so a contraction cannot hide a
// negation from the count. A possessive "'s" goes: "Jupiter's" is Jupiter.
inline std::vector<Token> Tokens(const std::string& in) {
    std::string s = NormaliseSpaces(in);
    // Curly apostrophes (U+2019, E2 80 99) to straight ones.
    for (size_t p; (p = s.find("\xE2\x80\x99")) != std::string::npos;) s.replace(p, 3, "'");
    std::vector<Token> out;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = (unsigned char)s[i];
        if (std::isdigit(c)) {
            std::string num;
            while (i < s.size()) {
                const unsigned char d = (unsigned char)s[i];
                if (std::isdigit(d)) { num += (char)d; ++i; }
                else if ((d == ',' || d == '.') && i + 1 < s.size() &&
                         std::isdigit((unsigned char)s[i + 1]) && !num.empty()) {
                    if (d == '.') num += '.';     // a decimal point stays; a separator goes
                    ++i;
                } else break;
            }
            out.push_back({ num, true });
        } else if (std::isalpha(c) || c >= 0x80) {
            std::string w;
            while (i < s.size()) {
                const unsigned char d = (unsigned char)s[i];
                if (std::isalpha(d) || d >= 0x80) { w += (char)std::tolower(d); ++i; }
                else if (d == '\'' && i + 1 < s.size() && std::isalpha((unsigned char)s[i + 1])) {
                    // Contractions and possessives.
                    std::string rest;
                    size_t j = i + 1;
                    while (j < s.size() && std::isalpha((unsigned char)s[j]))
                        rest += (char)std::tolower((unsigned char)s[j++]);
                    if (rest == "t" && w.size() > 1 && w.back() == 'n') {
                        w.pop_back();
                        if (w == "ca") w = "can";
                        if (w == "wo") w = "will";
                        out.push_back({ w, false });
                        w = "not";
                    } else if (rest == "s") {
                        // possessive or "it's": drop the s
                    } else {
                        w += rest;   // o'clock, d'Arrest
                    }
                    i = j;
                    break;
                } else break;
            }
            if (!w.empty()) out.push_back({ w, false });
        } else {
            ++i;
        }
    }
    return out;
}

// Words that carry no claim of their own and may be added freely. Kept
// short on purpose: anything that can change a claim -- more, less, only,
// all, first, largest, never -- is a content word and must come from the
// source.
inline bool IsFunctionWord(const std::string& w) {
    static const char* kWords[] = {
        "a", "an", "the", "of", "in", "on", "at", "to", "from", "by", "for", "with", "as",
        "and", "or", "but", "is", "are", "was", "were", "be", "been", "being", "it", "its",
        "this", "that", "these", "those", "which", "who", "whose", "has", "have", "had",
        "also", "about", "into", "than", "then", "there", "their", "they", "them", "so",
        "while", "when", "where", "here", "what", "how", "can", "could", "would", "will",
        "did", "does", "do", "you", "your", "we", "our", "us", "s", nullptr };
    for (int i = 0; kWords[i]; ++i) if (w == kWords[i]) return true;
    return false;
}

inline bool IsNegation(const std::string& w) {
    return w == "not" || w == "no" || w == "never" || w == "nor" || w == "none" ||
           w == "nobody" || w == "nothing" || w == "without" || w == "cannot" ||
           w == "neither" || w == "nowhere";
}

inline std::string Stem(std::string w) {
    auto ends = [&](const char* suf) {
        const size_t n = std::char_traits<char>::length(suf);
        return w.size() > n && w.compare(w.size() - n, n, suf) == 0;
    };
    if (w.size() > 5 && ends("ing")) w.resize(w.size() - 3);
    else if (w.size() > 5 && ends("ies")) { w.resize(w.size() - 3); w += 'y'; }
    else if (w.size() > 4 && ends("ed")) w.resize(w.size() - 2);
    else if (w.size() > 4 && ends("es")) w.resize(w.size() - 2);
    else if (w.size() > 5 && ends("ly")) w.resize(w.size() - 2);
    else if (w.size() > 3 && ends("s") && !ends("ss")) w.resize(w.size() - 1);
    return w;
}

inline bool SameWord(const std::string& a, const std::string& b) {
    if (a == b) return true;
    const std::string sa = Stem(a), sb = Stem(b);
    if (sa == sb) return true;
    // A shared start of at least six letters: "observed" and "observation",
    // "discovered" and "discovery". Six, not five, so "large" does not
    // vouch for "larger" or "largest" (a superlative is a claim).
    size_t k = 0;
    while (k < sa.size() && k < sb.size() && sa[k] == sb[k]) ++k;
    return k >= 6 && sa.size() >= 6 && sb.size() >= 6 &&
           // ...and neither is the other plus a comparative ending.
           !(sa.size() > k && (sa.compare(k, std::string::npos, "er") == 0 ||
                               sa.compare(k, std::string::npos, "est") == 0)) &&
           !(sb.size() > k && (sb.compare(k, std::string::npos, "er") == 0 ||
                               sb.compare(k, std::string::npos, "est") == 0));
}

struct Verdict {
    bool ok = false;
    std::string why;    // for the log: which rule refused it
};

constexpr int kMaxLineWords = 45;

// Does `line` say only what `source` says? `names` are words always allowed
// anywhere: the target's own name ("Jupiter" may stand where the source
// says "It").
inline Verdict GroundedIn(const std::string& line, const std::string& source,
                          const std::vector<std::string>& names = {}) {
    Verdict v;
    const auto lt = Tokens(line);
    const auto st = Tokens(source);
    if (lt.empty()) { v.why = "empty"; return v; }

    int words = 0;
    for (const auto& t : lt) if (!t.number) ++words;
    int srcWords = 0;
    for (const auto& t : st) if (!t.number) ++srcWords;
    if (words + 0 > kMaxLineWords) { v.why = "longer than one sentence"; return v; }
    if (words > srcWords + 10) { v.why = "longer than its source"; return v; }

    std::vector<std::string> allowed;
    for (const auto& n : names)
        for (const auto& t : Tokens(n)) if (!t.number) allowed.push_back(t.text);

    // (a) numbers: each in the source, in the source's order.
    std::vector<std::string> sn;
    for (const auto& t : st) if (t.number) sn.push_back(t.text);
    size_t np = 0;
    for (const auto& t : lt) {
        if (!t.number) continue;
        bool found = false;
        while (np < sn.size()) { if (sn[np++] == t.text) { found = true; break; } }
        if (!found) { v.why = "the number " + t.text + " is not in its source, or out of order"; return v; }
    }

    // (c) negations: exactly as many as the source has.
    int ln = 0, sneg = 0;
    for (const auto& t : lt) if (!t.number && IsNegation(t.text)) ++ln;
    for (const auto& t : st) if (!t.number && IsNegation(t.text)) ++sneg;
    if (ln != sneg) { v.why = "its negations differ from its source"; return v; }

    // (b) content words: each a word of the source, in the source's order.
    std::vector<std::string> sw;
    for (const auto& t : st) if (!t.number && !IsFunctionWord(t.text)) sw.push_back(t.text);
    size_t wp = 0;
    int content = 0;
    for (const auto& t : lt) {
        if (t.number || IsFunctionWord(t.text) || IsNegation(t.text)) continue;
        bool isName = false;
        for (const auto& a : allowed) if (SameWord(t.text, a)) { isName = true; break; }
        if (isName) { ++content; continue; }
        ++content;
        bool found = false;
        size_t k = wp;
        while (k < sw.size()) { if (SameWord(t.text, sw[k++])) { found = true; break; } }
        if (!found) {
            // Distinguish "not there" from "there but out of order", for the log.
            bool anywhere = false;
            for (const auto& w : sw) if (SameWord(t.text, w)) { anywhere = true; break; }
            v.why = anywhere ? "\"" + t.text + "\" is out of its source's order"
                             : "\"" + t.text + "\" is not in its source";
            return v;
        }
        wp = k;
    }
    if (content < 3) { v.why = "too short to say anything"; return v; }
    v.ok = true;
    return v;
}

// ── The request and the reply ──────────────────────────────────

inline std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if ((unsigned char)c < 0x20) {
                    char hex[8];
                    std::snprintf(hex, sizeof(hex), "\\u%04x", (unsigned char)c);
                    out += hex;
                } else out += c;
        }
    }
    return out;
}

// What the model is told. One passage per candidate, numbered; it answers
// with the number it chose and one sentence. Everything it may say is in
// the passages, and GroundedIn holds it to that whatever it does.
inline std::string SystemPrompt() {
    return "You pick one fact for a public screen beside a telescope and reword it "
           "for a curious passer-by. Choose the fact a stranger would find most "
           "interesting. Use only the words, names and numbers in the fact you choose. "
           "Do not add anything that is not in it: no new numbers, names, comparisons "
           "or claims. Keep the fact's order. Reply with the fact's number, a colon, "
           "and one sentence of at most 40 words. Nothing else.";
}

inline std::string UserPrompt(const std::string& target, const std::vector<Fact>& cands) {
    std::string u = "Target: " + target + "\nFacts:\n";
    for (size_t i = 0; i < cands.size(); ++i)
        u += std::to_string(i + 1) + ". " + NormaliseSpaces(cands[i].text) + "\n";
    return u;
}

inline std::string RequestBody(const std::string& model, int threads, const std::string& target,
                               const std::vector<Fact>& cands) {
    std::string b = "{\"model\":\"" + JsonEscape(model) + "\",\"stream\":false,"
                    "\"options\":{\"temperature\":0.6,\"num_predict\":90";
    if (threads > 0) b += ",\"num_thread\":" + std::to_string(threads);
    b += "},\"messages\":[{\"role\":\"system\",\"content\":\"" + JsonEscape(SystemPrompt()) +
         "\"},{\"role\":\"user\",\"content\":\"" + JsonEscape(UserPrompt(target, cands)) + "\"}]}";
    return b;
}

inline void AppendUtf8(std::string& o, unsigned cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F));
        o += (char)(0x80 | (cp & 0x3F));
    } else {
        o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F));
        o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F));
    }
}

// The value of the string member `key` inside "message" of an Ollama
// /api/chat reply ({"message":{"role":"assistant","content":"..."}}).
// false if there is none or it is malformed.
inline bool ReplyContent(const std::string& body, std::string& out) {
    out.clear();
    size_t m = body.find("\"message\"");
    if (m == std::string::npos) return false;
    size_t k = body.find("\"content\"", m);
    if (k == std::string::npos) return false;
    size_t p = body.find(':', k + 9);
    if (p == std::string::npos) return false;
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' || body[p] == '\r')) ++p;
    if (p >= body.size() || body[p] != '"') return false;
    ++p;
    while (p < body.size()) {
        const char c = body[p++];
        if (c == '"') return true;
        if (c != '\\') { out += c; continue; }
        if (p >= body.size()) return false;
        const char e = body[p++];
        switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'b': case 'f': break;
            case 'u': {
                if (p + 4 > body.size()) return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i) {
                    const char h = body[p++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    else return false;
                }
                // A surrogate pair.
                if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= body.size() && body[p] == '\\' && body[p + 1] == 'u') {
                    unsigned lo = 0;
                    bool good = true;
                    for (int i = 0; i < 4; ++i) {
                        const char h = body[p + 2 + i];
                        lo <<= 4;
                        if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                        else good = false;
                    }
                    if (good && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        p += 6;
                    }
                }
                AppendUtf8(out, cp);
                break;
            }
            default: out += e;
        }
    }
    return false;
}

// "2: Jupiter is ..." -> choice 2 (1-based) and the sentence. The model is
// told the form; anything else is a refusal, and the first candidate goes
// up verbatim.
struct Choice {
    bool ok = false;
    int index = -1;          // 0-based into the candidates
    std::string line;
};

inline Choice ParseChoice(const std::string& reply, size_t candidates) {
    Choice c;
    std::string s = NormaliseSpaces(reply);
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '*' || s[i] == '#')) ++i;
    // "Fact 2:" is the one wrapper a small model reliably adds.
    if (s.compare(i, 4, "Fact") == 0 || s.compare(i, 4, "fact") == 0) {
        i += 4;
        while (i < s.size() && s[i] == ' ') ++i;
    }
    int n = 0;
    size_t d = i;
    while (i < s.size() && std::isdigit((unsigned char)s[i]) && i - d < 3) n = n * 10 + (s[i++] - '0');
    if (i == d) return c;
    while (i < s.size() && s[i] == ' ') ++i;
    if (i >= s.size() || (s[i] != ':' && s[i] != '.' && s[i] != ')' && s[i] != '-')) return c;
    ++i;
    while (i < s.size() && (s[i] == ' ' || s[i] == '*')) ++i;
    std::string line = s.substr(i);
    // Quotes and markdown round the sentence are not part of it.
    while (!line.empty() && (line.back() == ' ' || line.back() == '*' || line.back() == '"')) line.pop_back();
    while (!line.empty() && (line.front() == '"' || line.front() == '*')) line.erase(line.begin());
    if (n < 1 || (size_t)n > candidates || line.empty()) return c;
    c.ok = true;
    c.index = n - 1;
    c.line = line;
    return c;
}

// ── 4. The deck and the queue ──────────────────────────────────

constexpr size_t kQueueDepth  = 3;   // the owner: "about three facts picked ahead of time"
constexpr size_t kCandidates  = 4;   // facts the model chooses among, each time

struct Shown {
    std::string text;
    FactKind    kind = FactKind::None;
    uint32_t    id = 0;
    bool        worded = false;      // the model's wording, checked; false: the source verbatim
};

class FactRotation {
public:
    // A new target: a fresh deck, an empty queue, and a knowledge-base fact
    // up at once, verbatim. Returns the generation every later answer for
    // this target must carry.
    uint64_t SetTarget(const std::string& target, std::vector<Fact> facts, uint32_t seed) {
        ++m_gen;
        m_target = target;
        m_rng.seed(seed);
        m_all = std::move(facts);
        for (size_t i = 0; i < m_all.size(); ++i) m_all[i].id = (uint32_t)i;
        m_queue.clear();
        m_inFlight = false;
        m_current = Shown{};
        Refill();
        TakeFromDeck();
        return m_gen;
    }

    // Facts that arrive later for the same target (the capture history,
    // read off the UI thread). Shuffled into what is left of this cycle.
    void AddFacts(uint64_t gen, std::vector<Fact> facts) {
        if (gen != m_gen || facts.empty()) return;
        for (auto& f : facts) {
            f.id = (uint32_t)m_all.size();
            m_all.push_back(f);
            const size_t pos = m_remaining.empty()
                ? 0 : std::uniform_int_distribution<size_t>(0, m_remaining.size())(m_rng);
            m_remaining.insert(m_remaining.begin() + (long)pos, f.id);
        }
        if (m_current.kind == FactKind::None) TakeFromDeck();
    }

    // A rotation. The next queued line if there is one, else the next fact
    // from the deck verbatim. Never waits. true if what is shown changed.
    bool Advance() {
        if (!m_queue.empty()) {
            m_current = m_queue.front();
            m_queue.pop_front();
            return true;
        }
        const uint32_t before = m_current.id;
        const FactKind kb = m_current.kind;
        TakeFromDeck();
        return m_current.kind != kb || m_current.id != before;
    }

    // Whether to ask the model for the next line now, and from which
    // candidates. Only while fewer than three wait and nothing is already
    // being asked for -- so after the first fill, a new request starts
    // only when a rotation has taken one.
    bool WantWording(std::vector<Fact>& cands) {
        cands.clear();
        if (m_inFlight || m_queue.size() >= kQueueDepth || m_all.size() < 2) return false;
        if (m_remaining.empty()) Refill();
        for (uint32_t id : m_remaining)
            if (Eligible(id) && cands.size() < kCandidates) cands.push_back(m_all[id]);
        if (cands.empty()) {
            // What is left of this cycle is up now or queued: ask from the
            // next one.
            m_remaining.clear();
            Refill();
            for (uint32_t id : m_remaining)
                if (Eligible(id) && cands.size() < kCandidates) cands.push_back(m_all[id]);
            if (cands.empty()) return false;
        }
        m_inFlight = true;
        return true;
    }

    // The answer. `worded` false (refused by the check, unreachable, no
    // answer): the chosen fact goes in verbatim. A fact that a rotation
    // took from the deck while the model was thinking is dropped, so it
    // is never shown twice in a cycle; the next tick asks again.
    void Worded(uint64_t gen, uint32_t factId, const std::string& line, bool worded) {
        if (gen != m_gen) return;
        m_inFlight = false;
        auto it = std::find(m_remaining.begin(), m_remaining.end(), factId);
        if (it == m_remaining.end() || factId >= m_all.size()) return;
        m_remaining.erase(it);
        const Fact& f = m_all[factId];
        m_queue.push_back({ worded ? line : f.text, f.kind, f.id, worded });
    }

    // A request that will not be answered (cancelled for a recording).
    void Abandon(uint64_t gen) { if (gen == m_gen) m_inFlight = false; }

    const Shown&       Current()    const { return m_current; }
    size_t             Queued()     const { return m_queue.size(); }
    bool               InFlight()   const { return m_inFlight; }
    uint64_t           Generation() const { return m_gen; }
    const std::string& Target()     const { return m_target; }
    size_t             FactCount()  const { return m_all.size(); }
    size_t             LeftInCycle() const { return m_remaining.size(); }

private:
    // A new cycle: every fact, shuffled -- so each comes round once per
    // cycle -- with the one up now moved off the front, so a cycle boundary
    // never shows the same fact twice running. A new target opens on
    // knowledge: the history needs a database read, and the panel's first
    // words should be about the object.
    void Refill() {
        m_remaining.clear();
        for (const auto& f : m_all) m_remaining.push_back(f.id);
        std::shuffle(m_remaining.begin(), m_remaining.end(), m_rng);
        if (m_current.kind == FactKind::None) {
            auto k = std::find_if(m_remaining.begin(), m_remaining.end(),
                                  [&](uint32_t id) { return m_all[id].kind == FactKind::Knowledge; });
            if (k != m_remaining.end()) std::iter_swap(m_remaining.begin(), k);
        } else if (m_remaining.size() > 1 && m_remaining.front() == m_current.id) {
            const size_t j = std::uniform_int_distribution<size_t>(1, m_remaining.size() - 1)(m_rng);
            std::swap(m_remaining[0], m_remaining[j]);
        }
    }

    // Not the fact up now and not one already queued: those are left in
    // the cycle and taken later, so nothing is shown twice running or
    // queued twice.
    bool Eligible(uint32_t id) const {
        if (m_current.kind != FactKind::None && id == m_current.id) return false;
        for (const auto& q : m_queue) if (q.id == id) return false;
        return true;
    }

    void TakeFromDeck() {
        if (m_all.empty()) return;
        if (m_all.size() == 1) {               // one fact: it simply stays up
            m_current = { m_all[0].text, m_all[0].kind, m_all[0].id, false };
            return;
        }
        for (int pass = 0; pass < 2; ++pass) {
            if (m_remaining.empty()) Refill();
            for (auto it = m_remaining.begin(); it != m_remaining.end(); ++it) {
                if (!Eligible(*it)) continue;
                const uint32_t id = *it;
                m_remaining.erase(it);
                m_current = { m_all[id].text, m_all[id].kind, id, false };
                return;
            }
            // What is left of this cycle is all up now or queued: the rest
            // of it will come off the queue. Start the next one.
            m_remaining.clear();
        }
    }

    uint64_t m_gen = 0;
    std::string m_target;
    std::mt19937 m_rng{ 1 };
    std::vector<Fact> m_all;
    std::vector<uint32_t> m_remaining;
    std::deque<Shown> m_queue;
    Shown m_current;
    bool m_inFlight = false;
};

} // namespace raduk::core::objectfacts
