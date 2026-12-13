#pragma once
// ============================================================
//  MoonMapProject -- which sections of the Moon a project holds (phase 162)
//
//  One project is one full-Moon mosaic in the making. It remembers every
//  recording taken of every section (sky/MoonMap.h has the grid), over as
//  many nights as it takes, and answers the one question the map window
//  asks: is every section captured? When it is, the project is ready to
//  be stitched, and Manifest() is the list of files to hand the stitcher.
//  Stitching itself is another program's job.
//
//  Several projects over the months are how the Moon is compared with
//  itself, so a project is a small text file of its own and never a
//  setting.
//
//  A capture keeps the lighting and libration it was taken under. Two
//  sections taken a week apart do not match in shadow, and whoever
//  stitches them needs to be able to see that in the list.
//
//  Pure but for the file calls: tests/moon_map_project.cpp.
// ============================================================

#include "../sky/LunarFootprint.h"
#include "../sky/MoonMap.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace raduk::core {

struct MoonMapCapture {
    std::string section;            // "NE-A1"
    double   jdUt = 0.0;
    double   sunAltDeg = 0.0;       // over the section's aim point
    double   colongitudeDeg = 0.0;
    double   librLonDeg = 0.0, librLatDeg = 0.0;
    uint32_t frames = 0;
    int      frameW = 0, frameH = 0;
    std::string file;               // empty: marked by hand
};

// Phase 162h: where on the Moon the scope was when the owner focused
// (yellow on the map) or recorded (green), fixed to the surface. Kept
// in the project so the map draws them; the full record of a capture
// is its moon_* lines in the observation file beside the SER.
struct MoonMapFootprint {
    double jdUt = 0.0;
    double latDeg = 0.0, lonDeg = 0.0;   // under the frame centre
    double innerArcmin = 0.0;            // the circle surely covered
    uint32_t frames = 0;                 // 0 for a focus
    std::vector<std::pair<double, double>> edge;   // lat, lon
    std::string file;                    // the recording; empty for a focus

    raduk::sky::LunarFootprint AsFootprint() const {
        raduk::sky::LunarFootprint f;
        f.valid = edge.size() >= 3;
        f.onDisc = true;
        f.jdUt = jdUt;
        f.centreLatDeg = latDeg; f.centreLonDeg = lonDeg;
        f.innerArcmin = innerArcmin;
        f.edge = edge;
        return f;
    }
    static MoonMapFootprint From(const raduk::sky::LunarFootprint& f, const std::string& file, uint32_t frames) {
        MoonMapFootprint m;
        m.jdUt = f.jdUt; m.latDeg = f.centreLatDeg; m.lonDeg = f.centreLonDeg;
        m.innerArcmin = f.innerArcmin; m.edge = f.edge; m.file = file; m.frames = frames;
        return m;
    }
};

class MoonMapProject {
public:
    static constexpr const char* kMagic = "RadukCapture moon map 1";
    static constexpr const char* kExtension = ".moonmap";

    void Init(const std::string& name, int perSide, double createdJd) {
        m_name = name;
        m_perSide = perSide;
        m_createdJd = createdJd;
        m_sections = raduk::sky::BuildMoonSections(perSide);
        m_captures.clear();
        m_focus.clear();
        m_cover.clear();
        m_focusHit.assign(m_sections.size(), 0);
        m_coverHit.assign(m_sections.size(), 0);
    }

    bool Valid() const { return !m_sections.empty(); }
    const std::string& Name() const { return m_name; }
    int    PerSide() const { return m_perSide; }
    double CreatedJd() const { return m_createdJd; }
    const std::vector<raduk::sky::MoonSection>& Sections() const { return m_sections; }
    const std::vector<MoonMapCapture>& Captures() const { return m_captures; }

    const raduk::sky::MoonSection* Find(const std::string& id) const {
        for (const auto& s : m_sections) if (s.id == id) return &s;
        return nullptr;
    }

    int CaptureCount(const std::string& id) const {
        int n = 0;
        for (const auto& c : m_captures) if (c.section == id) ++n;
        return n;
    }
    bool IsCaptured(const std::string& id) const { return CaptureCount(id) > 0; }

    // The newest capture of a section, which is the one the manifest lists.
    const MoonMapCapture* Latest(const std::string& id) const {
        const MoonMapCapture* best = nullptr;
        for (const auto& c : m_captures)
            if (c.section == id && (!best || c.jdUt >= best->jdUt)) best = &c;
        return best;
    }

    // ── Nights (phase 162c) ───────────────────────────────────
    // Captures twelve hours or more apart are on different nights. A
    // night's sections are taken within a few hours, and two nights are
    // a day apart, so the gap has room either side.
    static constexpr double kNightGapDays = 0.5;

    int Nights() const {
        std::vector<double> jd;
        for (const auto& c : m_captures) jd.push_back(c.jdUt);
        std::sort(jd.begin(), jd.end());
        int n = 0;
        for (size_t i = 0; i < jd.size(); ++i)
            if (i == 0 || jd[i] - jd[i - 1] >= kNightGapDays) ++n;
        return n;
    }
    double LastCaptureJd() const {
        double last = 0.0;
        for (const auto& c : m_captures) if (c.jdUt > last) last = c.jdUt;
        return last;
    }

    int Total() const { return (int)m_sections.size(); }
    int Captured() const {
        int n = 0;
        for (const auto& s : m_sections) if (IsCaptured(s.id)) ++n;
        return n;
    }
    // Every section has at least one capture: ready to stitch.
    bool Complete() const { return Valid() && Captured() == Total(); }

    int QuadrantTotal(raduk::sky::MoonQuadrant q) const {
        int n = 0;
        for (const auto& s : m_sections) if (s.quad == q) ++n;
        return n;
    }
    int QuadrantCaptured(raduk::sky::MoonQuadrant q) const {
        int n = 0;
        for (const auto& s : m_sections) if (s.quad == q && IsCaptured(s.id)) ++n;
        return n;
    }
    bool QuadrantComplete(raduk::sky::MoonQuadrant q) const {
        return QuadrantTotal(q) > 0 && QuadrantCaptured(q) == QuadrantTotal(q);
    }

    // False for a section this grid does not have: a capture filed under
    // a name nobody can find again is worse than one refused. The same
    // recording filed twice under one section is kept once (162h: the
    // footprint and the run can both credit it).
    bool AddCapture(const MoonMapCapture& c) {
        if (!Find(c.section)) return false;
        if (!c.file.empty())
            for (const auto& o : m_captures)
                if (o.section == c.section && o.file == c.file) return true;
        m_captures.push_back(c);
        return true;
    }

    // Forget a section's captures (the files stay on disk). For one that
    // turned out soft, clouded or off target. A recording's footprint
    // goes with it once no section is left holding that recording.
    bool Clear(const std::string& id) {
        if (!Find(id)) return false;
        std::vector<MoonMapCapture> keep;
        std::vector<std::string> dropped;
        for (const auto& c : m_captures) {
            if (c.section != id) keep.push_back(c);
            else if (!c.file.empty()) dropped.push_back(c.file);
        }
        const bool changed = keep.size() != m_captures.size();
        m_captures.swap(keep);
        bool coverGone = false;
        for (const auto& f : dropped) {
            bool stillUsed = false;
            for (const auto& c : m_captures) if (c.file == f) stillUsed = true;
            if (stillUsed) continue;
            const size_t before = m_cover.size();
            m_cover.erase(std::remove_if(m_cover.begin(), m_cover.end(),
                                         [&](const MoonMapFootprint& m) { return m.file == f; }),
                          m_cover.end());
            coverGone = coverGone || m_cover.size() != before;
        }
        if (coverGone) Rehit(m_cover, m_coverHit);
        return changed;
    }

    // ── Footprints (phase 162h) ───────────────────────────────
    // A focus within this far and this soon of the last one is the same
    // focus, moved, so a run of focuser steps leaves one mark, not fifty.
    static constexpr double kFocusSameDeg  = 0.5;
    static constexpr double kFocusSameDays = 1.0 / 24.0;
    static constexpr size_t kMaxFocus = 200;

    const std::vector<MoonMapFootprint>& Focus() const { return m_focus; }
    const std::vector<MoonMapFootprint>& Covers() const { return m_cover; }

    void AddFocus(const MoonMapFootprint& f) {
        if (f.edge.size() < 3) return;
        if (!m_focus.empty()) {
            const MoonMapFootprint& b = m_focus.back();
            if (std::fabs(b.latDeg - f.latDeg) < kFocusSameDeg && std::fabs(b.lonDeg - f.lonDeg) < kFocusSameDeg &&
                std::fabs(f.jdUt - b.jdUt) < kFocusSameDays) {
                m_focus.back() = f;
                Rehit(m_focus, m_focusHit);
                return;
            }
        }
        m_focus.push_back(f);
        if (m_focus.size() > kMaxFocus) { m_focus.erase(m_focus.begin()); Rehit(m_focus, m_focusHit); }
        else Hit(f, m_focusHit);
    }

    // A recording's footprint, kept once per file.
    void AddCover(const MoonMapFootprint& f) {
        if (f.edge.size() < 3) return;
        if (!f.file.empty())
            for (auto& o : m_cover)
                if (o.file == f.file) { o = f; Rehit(m_cover, m_coverHit); return; }
        m_cover.push_back(f);
        Hit(f, m_coverHit);
    }

    // The owner has focused somewhere on this section.
    bool IsFocused(const std::string& id) const { return HitAt(id, m_focusHit); }
    // Some recording's footprint falls on this section, whole or not.
    bool IsCovered(const std::string& id) const { return HitAt(id, m_coverHit); }

    // A recording and where it fell: the footprint is kept, and every
    // section it holds whole is credited with it, as is a section the
    // run was filed under. A frame too wide to count (the whole disc in
    // one) is kept for the picture but credits nothing it was not filed
    // under. Returns the sections newly credited.
    std::vector<std::string> AddRecording(const raduk::sky::LunarFootprint& f, const std::string& file,
                                          uint32_t frames, int frameW, int frameH) {
        std::vector<std::string> got;
        if (!f.valid || !Valid()) return got;
        AddCover(MoonMapFootprint::From(f, file, frames));
        const bool fine = raduk::sky::FootprintFineEnough(f, m_perSide);
        for (const auto& s : m_sections) {
            const bool filed = !f.section.empty() && f.section == s.id;
            if (!filed && !(fine && f.onDisc && raduk::sky::FootprintHoldsSection(f, s))) continue;
            bool had = false;
            for (const auto& c : m_captures) if (c.section == s.id && !file.empty() && c.file == file) had = true;
            if (had) continue;
            MoonMapCapture c;
            c.section = s.id;
            c.jdUt = f.jdUt;
            c.sunAltDeg = SunAltAt(f, s.latDeg, s.lonDeg);
            c.colongitudeDeg = f.colongitudeDeg;
            c.librLonDeg = f.librLonDeg; c.librLatDeg = f.librLatDeg;
            c.frames = frames; c.frameW = frameW; c.frameH = frameH;
            c.file = file;
            if (AddCapture(c)) got.push_back(s.id);
        }
        return got;
    }

    // The Sun's height over a place, from the footprint's sub-solar point.
    static double SunAltAt(const raduk::sky::LunarFootprint& f, double latDeg, double lonDeg) {
        const double d = 3.14159265358979323846 / 180.0;
        const double a = latDeg * d, b = lonDeg * d, sa = f.subSolarLatDeg * d, sb = f.subSolarLonDeg * d;
        double c = std::cos(a) * std::cos(sa) * std::cos(b - sb) + std::sin(a) * std::sin(sa);
        if (c > 1.0) c = 1.0;
        if (c < -1.0) c = -1.0;
        return std::asin(c) / d;
    }

    // "17 of 84 sections (NE 5/21, NW 4/21, SW 4/21, SE 4/21)"
    std::string Summary() const {
        using Q = raduk::sky::MoonQuadrant;
        char b[200];
        std::snprintf(b, sizeof(b),
            "%d of %d sections (NE %d/%d, NW %d/%d, SW %d/%d, SE %d/%d)%s",
            Captured(), Total(),
            QuadrantCaptured(Q::NE), QuadrantTotal(Q::NE),
            QuadrantCaptured(Q::NW), QuadrantTotal(Q::NW),
            QuadrantCaptured(Q::SW), QuadrantTotal(Q::SW),
            QuadrantCaptured(Q::SE), QuadrantTotal(Q::SE),
            Complete() ? ": READY FOR MOSAIC" : "");
        return b;
    }

    // ── The file ──────────────────────────────────────────────
    std::string Serialize() const {
        std::ostringstream o;
        o << kMagic << "\n";
        o << "name=" << m_name << "\n";
        char b[64];
        std::snprintf(b, sizeof(b), "%.6f", m_createdJd);
        o << "created_jd=" << b << "\n";
        o << "sections_per_side=" << m_perSide << "\n";
        for (const auto& c : m_captures) {
            char line[256];
            std::snprintf(line, sizeof(line), "capture=%s|%.6f|%.2f|%.2f|%.2f|%.2f|%u|%d|%d|",
                          c.section.c_str(), c.jdUt, c.sunAltDeg, c.colongitudeDeg,
                          c.librLonDeg, c.librLatDeg, c.frames, c.frameW, c.frameH);
            o << line << c.file << "\n";
        }
        for (const auto& f : m_focus) o << "focus=" << FootprintFields(f) << "\n";
        for (const auto& f : m_cover) o << "cover=" << FootprintFields(f) << "|" << f.file << "\n";
        return o.str();
    }

    bool Parse(const std::string& text, std::string& why) {
        std::istringstream in(text);
        std::string ln;
        if (!std::getline(in, ln)) { why = "empty file"; return false; }
        Chomp(ln);
        if (ln != kMagic) { why = "not a moon map file"; return false; }

        std::string name;
        double created = 0.0;
        int perSide = 0;
        std::vector<MoonMapCapture> caps;
        std::vector<MoonMapFootprint> focus, cover;
        int n = 1;
        while (std::getline(in, ln)) {
            ++n;
            Chomp(ln);
            if (ln.empty() || ln[0] == '#') continue;
            const size_t eq = ln.find('=');
            if (eq == std::string::npos) { why = "line " + std::to_string(n) + ": no '='"; return false; }
            const std::string key = ln.substr(0, eq), val = ln.substr(eq + 1);
            if (key == "name") name = val;
            else if (key == "created_jd") created = std::atof(val.c_str());
            else if (key == "sections_per_side") perSide = std::atoi(val.c_str());
            else if (key == "capture") {
                // Nine fields, then the path, which is the rest of the line.
                std::vector<std::string> f;
                size_t a = 0;
                for (int i = 0; i < 9; ++i) {
                    const size_t bar = val.find('|', a);
                    if (bar == std::string::npos) break;
                    f.push_back(val.substr(a, bar - a));
                    a = bar + 1;
                }
                if (f.size() != 9) { why = "line " + std::to_string(n) + ": a capture needs ten fields"; return false; }
                MoonMapCapture c;
                c.section        = f[0];
                c.jdUt           = std::atof(f[1].c_str());
                c.sunAltDeg      = std::atof(f[2].c_str());
                c.colongitudeDeg = std::atof(f[3].c_str());
                c.librLonDeg     = std::atof(f[4].c_str());
                c.librLatDeg     = std::atof(f[5].c_str());
                c.frames         = (uint32_t)std::strtoul(f[6].c_str(), nullptr, 10);
                c.frameW         = std::atoi(f[7].c_str());
                c.frameH         = std::atoi(f[8].c_str());
                c.file           = val.substr(a);
                caps.push_back(c);
            }
            else if (key == "focus" || key == "cover") {
                // Phase 162h. A damaged footprint line is skipped, not
                // fatal: it is a picture of where the scope was, and the
                // captures do not depend on it.
                MoonMapFootprint f;
                if (ParseFootprintFields(val, key == "cover", f))
                    (key == "cover" ? cover : focus).push_back(f);
            }
            // An unknown key is a newer version's; it is passed over.
        }
        if (perSide < raduk::sky::MOONMAP_MIN_SIDE || perSide > raduk::sky::MOONMAP_MAX_SIDE) {
            why = "sections_per_side is missing or out of range";
            return false;
        }
        Init(name, perSide, created);
        for (const auto& c : caps)
            if (!AddCapture(c)) { why = "a capture names section '" + c.section + "', which this grid has not got"; return false; }
        m_focus = focus;
        m_cover = cover;
        Rehit(m_focus, m_focusHit);
        Rehit(m_cover, m_coverHit);
        return true;
    }

    bool Save(const std::string& path) const {
        // Written beside the file and moved over it, so a crash mid-write
        // cannot leave a month of nights as half a file.
        const std::string tmp = path + ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f) return false;
            f << Serialize();
            if (!f.good()) return false;
        }
        std::remove(path.c_str());
        return std::rename(tmp.c_str(), path.c_str()) == 0;
    }

    bool Load(const std::string& path, std::string& why) {
        std::ifstream f(path, std::ios::binary);
        if (!f) { why = "could not open " + path; return false; }
        std::stringstream ss;
        ss << f.rdbuf();
        return Parse(ss.str(), why);
    }

    // What to give the stitcher: one line a section, in capture order,
    // with the newest recording of it and the light it was taken in.
    std::string Manifest() const {
        std::ostringstream o;
        o << "# Moon map: " << m_name << "\n";
        o << "# " << Summary() << "\n";
        o << "# section  lat  lon  JD(UT)  sun_alt  colongitude  libration_lon  libration_lat  frames  file\n";
        for (const auto& s : m_sections) {
            const MoonMapCapture* c = Latest(s.id);
            char b[200];
            if (!c) {
                std::snprintf(b, sizeof(b), "%-7s %+6.1f %+7.1f  MISSING\n",
                              s.id.c_str(), s.latDeg, s.lonDeg);
                o << b;
                continue;
            }
            std::snprintf(b, sizeof(b), "%-7s %+6.1f %+7.1f  %.5f  %5.1f  %6.1f  %+5.1f  %+5.1f  %6u  ",
                          s.id.c_str(), s.latDeg, s.lonDeg, c->jdUt, c->sunAltDeg,
                          c->colongitudeDeg, c->librLonDeg, c->librLatDeg, c->frames);
            o << b << (c->file.empty() ? "(marked by hand)" : c->file) << "\n";
        }
        return o.str();
    }

    // A project's name as a file and folder name.
    static std::string SafeName(std::string s) {
        for (char& c : s)
            if (!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
        if (s.empty()) s = "moon";
        return s;
    }

private:
    // jd|lat|lon|inner|frames|lat,lon;lat,lon;...
    static std::string FootprintFields(const MoonMapFootprint& f) {
        char b[160];
        std::snprintf(b, sizeof(b), "%.6f|%.3f|%.3f|%.3f|%u|", f.jdUt, f.latDeg, f.lonDeg, f.innerArcmin, f.frames);
        std::string o = b;
        for (size_t i = 0; i < f.edge.size(); ++i) {
            std::snprintf(b, sizeof(b), "%s%.3f,%.3f", i ? ";" : "", f.edge[i].first, f.edge[i].second);
            o += b;
        }
        return o;
    }
    static bool ParseFootprintFields(const std::string& val, bool withFile, MoonMapFootprint& f) {
        std::vector<std::string> p;
        size_t a = 0;
        const int fields = 6;
        for (int i = 0; i < fields; ++i) {
            const size_t bar = val.find('|', a);
            if (bar == std::string::npos) {
                if (i == fields - 1 && !withFile) { p.push_back(val.substr(a)); a = val.size(); break; }
                return false;
            }
            p.push_back(val.substr(a, bar - a));
            a = bar + 1;
        }
        if ((int)p.size() != fields) return false;
        f.jdUt = std::atof(p[0].c_str());
        f.latDeg = std::atof(p[1].c_str());
        f.lonDeg = std::atof(p[2].c_str());
        f.innerArcmin = std::atof(p[3].c_str());
        f.frames = (uint32_t)std::strtoul(p[4].c_str(), nullptr, 10);
        if (withFile) f.file = val.substr(a);
        const std::string& e = p[5];
        size_t q = 0;
        while (q < e.size()) {
            size_t semi = e.find(';', q);
            if (semi == std::string::npos) semi = e.size();
            const std::string pr = e.substr(q, semi - q);
            const size_t comma = pr.find(',');
            if (comma != std::string::npos) {
                const double lat = std::atof(pr.substr(0, comma).c_str());
                const double lon = std::atof(pr.substr(comma + 1).c_str());
                if (lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) f.edge.push_back({lat, lon});
            }
            q = semi + 1;
        }
        return f.edge.size() >= 3 && f.latDeg >= -90.0 && f.latDeg <= 90.0;
    }

    // Which sections a footprint falls on, kept per section so drawing
    // does not test every footprint against every section every frame.
    void Hit(const MoonMapFootprint& m, std::vector<char>& hit) const {
        hit.resize(m_sections.size(), 0);
        const raduk::sky::LunarFootprint f = m.AsFootprint();
        for (size_t i = 0; i < m_sections.size(); ++i)
            if (!hit[i] && raduk::sky::FootprintTouchesSection(f, m_sections[i])) hit[i] = 1;
    }
    void Rehit(const std::vector<MoonMapFootprint>& all, std::vector<char>& hit) const {
        hit.assign(m_sections.size(), 0);
        for (const auto& m : all) Hit(m, hit);
    }
    bool HitAt(const std::string& id, const std::vector<char>& hit) const {
        for (size_t i = 0; i < m_sections.size() && i < hit.size(); ++i)
            if (m_sections[i].id == id) return hit[i] != 0;
        return false;
    }

    static void Chomp(std::string& s) {
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    }

    std::string m_name;
    int    m_perSide = 0;
    double m_createdJd = 0.0;
    std::vector<raduk::sky::MoonSection> m_sections;
    std::vector<MoonMapCapture> m_captures;
    std::vector<MoonMapFootprint> m_focus, m_cover;     // phase 162h
    std::vector<char> m_focusHit, m_coverHit;
};

} // namespace raduk::core
