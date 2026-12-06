#pragma once
// ============================================================
// IniKeep.h -- a hand edit of rig.ini is not overwritten (2026-12-06)
//
// On 2026-12-06 the owner set AutorunSeeingPct=0 and AutorunRefocusEvery=0
// in rig.ini, twice, and both times the report afterwards still had 80 and
// 3. RigConfig::Save writes every key from what the app loaded at start,
// and a dozen things call it (a dialog closed, a helper dismissed, a
// setting changed), so an edit made while the app ran was put back at the
// next save.
//
// The rule: a key whose text on disk is no longer what the app read at
// start was edited by hand, and the edit wins; Save leaves that key alone
// and says so once. It takes effect at the next start, when it is read.
// A key the app never read is written as before.
//
// Pure: strings in, a decision out. tests/ini_keep.cpp.
// ============================================================

#include <map>
#include <mutex>
#include <set>
#include <string>

namespace raduk::core {

class IniKeep {
public:
    // What the loader read: present or absent, and the text.
    void Loaded(const std::string& key, bool present, const std::string& raw) {
        std::lock_guard<std::mutex> lk(m_mx);
        m_loaded[key] = Seen{present, Trim(raw)};
    }

    // Whether Save may write `key` now. `present`/`raw`: the key on disk at
    // this moment. `why` is set, once per key, when the edit is kept.
    bool MayWrite(const std::string& key, bool present, const std::string& raw, std::string* why = nullptr) {
        std::lock_guard<std::mutex> lk(m_mx);
        const auto it = m_loaded.find(key);
        if (it == m_loaded.end()) return true;          // never read: as before
        const Seen& was = it->second;
        const std::string now = Trim(raw);
        bool edited = false;
        if (present && !was.present) edited = true;               // added while running
        else if (present && was.present && now != was.raw) edited = true;   // changed while running
        if (!edited) return true;                        // as loaded, or removed: the app's value goes back
        if (why && m_told.insert(key).second)
            *why = key + "=" + now + " was edited while the app ran: kept (it takes effect at the next start; "
                   "the app had " + (was.present ? was.raw : std::string("no value")) + ")";
        return false;
    }

    // The app wrote `key`: that is now what is on disk, not a hand edit.
    void Wrote(const std::string& key, const std::string& raw) {
        std::lock_guard<std::mutex> lk(m_mx);
        const auto it = m_loaded.find(key);
        if (it != m_loaded.end()) it->second = Seen{true, Trim(raw)};
    }

    size_t Known() const { std::lock_guard<std::mutex> lk(m_mx); return m_loaded.size(); }

private:
    struct Seen { bool present = false; std::string raw; };
    static std::string Trim(const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return {};
        const size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }
    mutable std::mutex m_mx;
    std::map<std::string, Seen> m_loaded;
    std::set<std::string> m_told;
};

}  // namespace raduk::core
