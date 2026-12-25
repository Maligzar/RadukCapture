#pragma once
// ============================================================
//  GrsDesk -- phase 225: the Red Spot measurement database, fetched
//  from JUPOS and kept on this PC
//
//  Off the UI thread, like JupiterDesk. Once a week at most, and only when
//  Jupiter is asked about (J, or Jupiter as the target): read JUPOS's
//  rPosiData.htm for the newest "PosDataMEA-<date>.zip"; when it is newer
//  than the one kept, fetch it (about 37 MB), keep it, and take every Red
//  Spot measurement out of its .mea files into the table
//  data\grs\grs_measurements.csv (sky/GrsData.h). Rows of other sources
//  in that table are kept as they are; the archives are kept too.
//  Nothing about the site is sent: one plain GET of a public page and a
//  public file. Through SatDesk::HttpGet, so Offline=1 means no fetch and
//  the table on disk is used as it is.
//
//  JUPOS states no terms for reuse, so data\grs\ is never committed
//  (.gitignore) and nothing here sends it anywhere.
//
//  The owner's WinJUPOS .mea files (rig.ini GrsOwnMeaFolder) are read on
//  each Load by the same parser, source "own".
//
//  The fit and its backtest run after each load or fetch; Model() is the
//  result, or !Have() when there is not enough for a fit, and the caller
//  falls back to rig.ini's figure.
// ============================================================

#include "../sky/GrsData.h"
#include "Paths.h"
#include "SatDesk.h"   // the shared HTTPS client

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace raduk::core {

class GrsDesk {
public:
    static constexpr double kCheckDays = 7.0;

    ~GrsDesk() { if (m_thread.joinable()) m_thread.join(); }

    static std::string Folder()      { return Paths::Data() + "\\grs"; }
    static std::string TablePath()   { return Folder() + "\\grs_measurements.csv"; }
    static std::string CheckedPath() { return Folder() + "\\checked.txt"; }

    // Read the table and the owner's folder, fit. On the caller's thread:
    // a table of some thousands of rows reads and fits in well under a second.
    void Load() {
        std::vector<raduk::sky::grs::Measure> all;
        {
            std::ifstream in(TablePath());
            std::string line;
            raduk::sky::grs::Measure m;
            while (in && std::getline(in, line))
                if (raduk::sky::grs::ParseCsvLine(line, m) && m.source != "own") all.push_back(m);
        }
        int own = 0;
        const std::string folder = RigConfig::Get().grsOwnMeaFolder;
        if (!folder.empty()) {
            std::error_code ec;
            for (const auto& f : std::filesystem::directory_iterator(folder, ec)) {
                if (!f.is_regular_file(ec)) continue;
                const std::string name = f.path().filename().string();
                if (!raduk::sky::grs::EndsMea(name)) continue;
                std::ifstream in(f.path(), std::ios::binary);
                const std::string b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                const auto ms = raduk::sky::grs::ParseMea((const uint8_t*)b.data(), b.size(), "own", name);
                own += (int)ms.size();
                all.insert(all.end(), ms.begin(), ms.end());
            }
            if (ec) Say("could not read GrsOwnMeaFolder " + folder + ": " + ec.message());
        }
        Fit(all, own);
    }

    // A run that must not fetch (a scenario sandbox): Refresh says why,
    // once, and does nothing.
    void SetNoFetch(const std::string& why) { m_noFetch = why; }

    // Look for a newer archive, at most once a week unless forced.
    void Refresh(bool force) {
        if (!m_noFetch.empty()) {
            if (!m_noFetchSaid) { m_noFetchSaid = true; Say(m_noFetch + "; using the table as it is."); }
            return;
        }
        if (!force && DaysSinceChecked() < kCheckDays) return;
        if (m_busy.exchange(true)) return;
        if (m_thread.joinable()) m_thread.join();
        m_thread = std::thread([this]() { Fetch(); m_busy.store(false); });
    }
    bool Busy() const { return m_busy.load(); }

    bool Have() const { std::lock_guard<std::mutex> lk(m_mutex); return m_have; }
    raduk::sky::jupiter::GrsModel Model() const { std::lock_guard<std::mutex> lk(m_mutex); return m_model; }
    // Why there is no fit, for the log: "no table yet", "fewer than 15 ...".
    std::string Why() const { std::lock_guard<std::mutex> lk(m_mutex); return m_why; }
    // When the table was last written (Unix seconds), 0 when there is none.
    int64_t TableUnix() const {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(TablePath(), ec);
        if (ec) return 0;
        const auto sys = std::chrono::time_point_cast<std::chrono::seconds>(
            t - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
        return (int64_t)std::chrono::system_clock::to_time_t(sys);
    }

    std::vector<std::string> TakeMessages() {
        std::lock_guard<std::mutex> lk(m_mutex);
        std::vector<std::string> m; m.swap(m_msgs); return m;
    }

private:
    void Say(const std::string& s) { std::lock_guard<std::mutex> lk(m_mutex); m_msgs.push_back("[GRS] " + s); }

    double DaysSinceChecked() const {
        std::ifstream in(CheckedPath());
        long long t = 0;
        if (!(in >> t) || t <= 0) return 1e9;
        return (double)((long long)std::time(nullptr) - t) / 86400.0;
    }
    static std::string KeptArchive() {
        std::ifstream in(CheckedPath());
        long long t = 0; std::string name;
        in >> t >> name;
        return name;
    }
    static void NoteChecked(const std::string& archive) {
        std::ofstream out(CheckedPath(), std::ios::trunc);
        if (out) out << (long long)std::time(nullptr) << " " << archive << "\n";
    }

    void Fit(const std::vector<raduk::sky::grs::Measure>& all, int own) {
        const auto f = raduk::sky::grs::FitDrift(all);
        std::lock_guard<std::mutex> lk(m_mutex);
        m_have = f.ok;
        if (!f.ok) {
            m_why = all.empty() ? std::string("no measurements yet (fetched from JUPOS when online)") : f.why;
            m_msgs.push_back("[GRS] no fit from the measurement table: " + m_why + "; rig.ini's figure is used.");
            return;
        }
        const auto err = raduk::sky::grs::Backtest(all);
        std::string src = "JUPOS";
        if (own > 0) src += " and own WinJUPOS measurements";
        m_model = raduk::sky::grs::ModelFromFit(f, err, src);
        m_why.clear();
        char b[256];
        std::snprintf(b, sizeof(b), "from %s: System II %.1f on %s, drift %+.2f deg a month (%d of %d days in %d days "
                      "agree, scatter %.1f deg); 68%% error %.1f deg 30 days out, %.1f at 90.",
                      raduk::sky::grs::SourceLine(m_model).c_str(), m_model.lonSysII,
                      raduk::sky::grs::IsoDate(m_model.epochJd).c_str(), m_model.driftDegPerMonth, f.kept, f.days,
                      (int)raduk::sky::grs::kWindowDays, f.sd,
                      err.size() > 0 ? err[0].second : 0.0, err.size() > 2 ? err[2].second : 0.0);
        m_msgs.push_back(std::string("[GRS] ") + b);
    }

    void Fetch() {
        std::string page;
        if (!SatDesk::HttpGet(L"jupos.org", L"/rPosiData.htm", page)) {
            Say(SatDesk::FailWhy("could not reach jupos.org") + "; keeping the table on this PC.");
            return;
        }
        const std::string name = raduk::sky::grs::NewestArchive(page);
        if (name.empty()) { Say("jupos.org's data page links no measurement archive now; keeping the table on this PC."); return; }
        std::error_code ec;
        std::filesystem::create_directories(Folder(), ec);
        if (name == KeptArchive()) { NoteChecked(name); return; }
        std::string zipBytes;
        const std::wstring path = L"/etc/" + std::wstring(name.begin(), name.end());
        if (!SatDesk::HttpGet(L"jupos.org", path.c_str(), zipBytes, 128u * 1024u * 1024u)) {
            Say(SatDesk::FailWhy(("could not fetch " + name + " from jupos.org").c_str()) + "; keeping the table on this PC.");
            return;
        }
        int files = 0;
        const auto fresh = raduk::sky::grs::FromArchive(zipBytes, "JUPOS", &files);
        if (fresh.empty()) { Say(name + " held no Red Spot measurements this app can read; keeping the table on this PC."); return; }
        {   // the archive itself, kept beside the table
            std::ofstream z(Folder() + "\\" + name, std::ios::binary | std::ios::trunc);
            if (z) z.write(zipBytes.data(), (std::streamsize)zipBytes.size());
        }
        // The new table: the archive's rows, and every row of another source
        // as it was. Written beside, then put in place.
        std::vector<std::string> keep;
        {
            std::ifstream in(TablePath());
            std::string line;
            raduk::sky::grs::Measure m;
            while (in && std::getline(in, line))
                if (raduk::sky::grs::ParseCsvLine(line, m) && m.source != "JUPOS") keep.push_back(line);
        }
        const std::string tmp = TablePath() + ".new";
        {
            std::ofstream out(tmp, std::ios::trunc);
            if (!out) { Say("could not write " + tmp + "."); return; }
            out << raduk::sky::grs::CsvHeader();
            out << "# " << name << ", fetched from jupos.org\n";
            for (const auto& m : fresh) out << raduk::sky::grs::CsvLine(m) << "\n";
            for (const auto& l : keep) out << l << "\n";
        }
        std::filesystem::rename(tmp, TablePath(), ec);
        if (ec) { Say("could not replace " + TablePath() + ": " + ec.message()); return; }
        NoteChecked(name);
        char b[200];
        std::snprintf(b, sizeof(b), "%zu Red Spot measurements from %d measurers' files in %s, from jupos.org.",
                      fresh.size(), files, name.c_str());
        Say(b);
        Load();
    }

    mutable std::mutex m_mutex;
    bool m_have = false;
    raduk::sky::jupiter::GrsModel m_model;
    std::string m_why = "not loaded";
    std::vector<std::string> m_msgs;
    std::atomic<bool> m_busy{false};
    std::thread m_thread;
    std::string m_noFetch;
    bool m_noFetchSaid = false;
};

}  // namespace raduk::core
