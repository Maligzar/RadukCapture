#pragma once
// ============================================================
// BuildFreshness.h -- is this exe built from the checkout it sits in?
//
// The owner, 2026-12-12: "I think that there is a UI gap between the
// Emulator and the Hardware build. The panels in the emulator look more
// current." There is no such gap in the code: both configurations
// compile the same panels (docs/Build-Parity.md, checked in CI by
// tools/build_parity_check.py). The gap was in the exes.
// launch_emulator.bat rebuilds the emulator before every launch; nothing
// rebuilt the hardware exe except build_all.bat. On 2026-12-11 the scope
// ran from 17:44 to 22:36 on a hardware exe built on Dec 8 from c97643a
// (#315), four merges behind master, while the emulator was current.
//
// So the exe now checks itself at startup. It knows the commit it was
// built from (RADUK_COMMIT_A, src/Version.h). If it sits inside a git
// checkout (build\Release is two folders below the repository) it reads
// that checkout's HEAD straight from .git -- no git.exe, no network --
// and says so in the title bar and the notification bar when the two
// differ: a pull happened and this exe was not rebuilt.
//
// Contract:
//   - Read only. Never writes, never blocks startup, never throws.
//   - Unknown is not stale: no .git, an unreadable ref, a build outside
//     CMake ("unknown" commit) all give State::Unknown and no warning.
//   - Uncommitted edits are not detected; a pull or a checkout is.
//
// Pure apart from file reads, so tests/build_freshness.cpp runs it on a
// fake .git folder.
// ============================================================

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace raduk::core::freshness {

enum class State { Current, Stale, Unknown };

struct Result {
    State       state = State::Unknown;
    std::string built;      // the commit the exe was built from (short)
    std::string checkout;   // the checkout's HEAD (full sha), when read
    std::string why;        // for the log, every state
};

inline bool IsHex(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!std::isxdigit((unsigned char)c)) return false;
    return true;
}

inline std::string Trim(std::string s) {
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    return s.substr(i);
}

inline bool ReadFirstLine(const std::filesystem::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::getline(f, out);
    out = Trim(out);
    return true;
}

// The .git folder of the checkout holding `start`, looking at most
// `maxUp` folders up. A .git FILE ("gitdir: <path>", a worktree) is
// followed. Empty when there is none.
inline std::filesystem::path FindGitDir(std::filesystem::path start, int maxUp = 4) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (start.is_relative()) {
        const fs::path abs = fs::absolute(start, ec);
        if (!ec) start = abs;
    }
    for (int i = 0; i <= maxUp && !start.empty(); ++i) {
        const fs::path g = start / ".git";
        if (fs::is_directory(g, ec)) return g;
        if (fs::is_regular_file(g, ec)) {
            std::string line;
            if (ReadFirstLine(g, line) && line.rfind("gitdir:", 0) == 0) {
                fs::path d = Trim(line.substr(7));
                if (d.is_relative()) d = start / d;
                if (fs::is_directory(d, ec)) return d;
            }
            return {};
        }
        const fs::path up = start.parent_path();
        if (up == start) break;
        start = up;
    }
    return {};
}

// HEAD as a full sha: a detached HEAD, a loose ref, or packed-refs.
// A worktree's refs live in its "commondir". Empty, with `why`, when
// it cannot be read.
inline std::string ResolveHead(const std::filesystem::path& gitDir, std::string& why) {
    namespace fs = std::filesystem;
    std::string head;
    if (!ReadFirstLine(gitDir / "HEAD", head)) { why = "no HEAD in " + gitDir.string(); return ""; }
    if (head.rfind("ref:", 0) != 0) {
        if (head.size() == 40 && IsHex(head)) return head;
        why = "HEAD is neither a ref nor a sha";
        return "";
    }
    const std::string ref = Trim(head.substr(4));
    fs::path common = gitDir;
    std::string cd;
    if (ReadFirstLine(gitDir / "commondir", cd) && !cd.empty()) {
        fs::path c = cd;
        common = c.is_relative() ? gitDir / c : c;
    }
    for (const fs::path& base : {gitDir, common}) {
        std::string sha;
        if (ReadFirstLine(base / fs::path(ref), sha) && sha.size() == 40 && IsHex(sha)) return sha;
    }
    for (const fs::path& base : {gitDir, common}) {
        std::ifstream pr(base / "packed-refs", std::ios::binary);
        std::string line;
        while (pr && std::getline(pr, line)) {
            line = Trim(line);
            if (line.size() > 41 && line[40] == ' ' && line.substr(41) == ref) {
                const std::string sha = line.substr(0, 40);
                if (IsHex(sha)) return sha;
            }
        }
    }
    why = "could not resolve " + ref;
    return "";
}

// The comparison alone. `built` is the short sha the exe carries.
inline Result Compare(const std::string& built, const std::string& headSha) {
    Result r;
    r.built = built;
    r.checkout = headSha;
    if (built.size() < 7 || !IsHex(built)) {
        r.why = "the exe does not know its commit (" + built + ")";
        return r;
    }
    if (headSha.size() != 40 || !IsHex(headSha)) {
        r.why = "the checkout's HEAD could not be read";
        return r;
    }
    auto lower = [](std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; };
    if (lower(headSha).rfind(lower(built), 0) == 0) {
        r.state = State::Current;
        r.why = "built from the checkout's HEAD " + built;
    } else {
        r.state = State::Stale;
        r.why = "built from " + built + ", the checkout is at " + headSha.substr(0, 7);
    }
    return r;
}

// Everything, from the folder the exe is in.
inline Result CheckExeDir(const std::string& built, const std::filesystem::path& exeDir) {
    const auto git = FindGitDir(exeDir);
    if (git.empty()) {
        Result r;
        r.built = built;
        r.why = "not inside a git checkout";
        return r;
    }
    std::string why;
    const std::string head = ResolveHead(git, why);
    Result r = Compare(built, head);
    if (head.empty() && !why.empty()) r.why = why;
    return r;
}

// The words the owner sees. Empty unless the exe is stale.
inline std::wstring Notice(const Result& r, bool emulator) {
    if (r.state != State::Stale) return L"";
    const std::wstring built(r.built.begin(), r.built.end());
    const std::string h7 = r.checkout.substr(0, 7);
    const std::wstring head(h7.begin(), h7.end());
    return L"This exe is OUT OF DATE: built from " + built + L", the checkout is at " + head +
           L". Close it and run " + (emulator ? L"launch_emulator.bat" : L"launch_hardware.bat") +
           L" (or build_all.bat) so the panels match master.";
}

// The title bar's tag. Empty unless stale.
inline const wchar_t* TitleTag(const Result& r) {
    return r.state == State::Stale ? L"  [OUT OF DATE - rebuild]" : L"";
}

} // namespace raduk::core::freshness
