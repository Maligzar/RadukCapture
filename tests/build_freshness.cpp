// ============================================================
//  BuildFreshness: does the exe know it is older than its checkout?
//
//  2026-12-11: the scope ran for five hours on a hardware exe built
//  four merges earlier, while the emulator was current, and the owner
//  saw "newer panels in the emulator". The panels are the same code;
//  the exe was stale. These checks build fake .git folders and make
//  sure the startup check reads every way git keeps HEAD, calls a
//  pulled-but-not-rebuilt checkout stale, and never calls an unknown
//  one stale.
// ============================================================

#include "core/BuildFreshness.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace raduk::core::freshness;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static void Put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

static const std::string kA = "6b25116495639556adbf403685c762347309f79b";
static const std::string kB = "c97643a0000000000000000000000000000000ab";

int main() {
    printf("\n=== Build freshness: the exe against its checkout ===\n");
    const fs::path tmp = fs::temp_directory_path() / "raduk_build_freshness";
    std::error_code ec;
    fs::remove_all(tmp, ec);

    printf("\n1. The comparison\n");
    Check(Compare("6b25116", kA).state == State::Current, "same commit is current");
    Check(Compare("6B25116", kA).state == State::Current, "case does not matter");
    Check(Compare("6b251164", kA).state == State::Current, "a longer short sha still matches");
    Check(Compare("c97643a", kA).state == State::Stale, "another commit is stale");
    Check(Compare("unknown", kA).state == State::Unknown, "a build outside CMake is unknown, not stale");
    Check(Compare("6b2", kA).state == State::Unknown, "too short to trust is unknown");
    Check(Compare("6b25116", "").state == State::Unknown, "no HEAD is unknown, not stale");

    printf("\n2. Reading HEAD the ways git keeps it\n");
    {
        const fs::path repo = tmp / "loose";
        Put(repo / ".git" / "HEAD", "ref: refs/heads/master\n");
        Put(repo / ".git" / "refs" / "heads" / "master", kA + "\n");
        fs::create_directories(repo / "build" / "Release");
        const Result r = CheckExeDir("6b25116", repo / "build" / "Release");
        Check(r.state == State::Current, "loose ref, exe two folders down", r.why);
        const Result s = CheckExeDir("c97643a", repo / "build" / "Release");
        Check(s.state == State::Stale, "a pull without a rebuild is stale", s.why);
        Check(s.why.find("c97643a") != std::string::npos && s.why.find("6b25116") != std::string::npos,
              "the log line names both commits", s.why);
    }
    {
        const fs::path repo = tmp / "packed";
        Put(repo / ".git" / "HEAD", "ref: refs/heads/master\r\n");
        Put(repo / ".git" / "packed-refs",
            "# pack-refs with: peeled fully-peeled sorted \n" + kB + " refs/heads/other\n" + kA + " refs/heads/master\n");
        fs::create_directories(repo / "build_emu" / "Release");
        Check(CheckExeDir("6b25116", repo / "build_emu" / "Release").state == State::Current,
              "packed-refs, CRLF HEAD");
    }
    {
        const fs::path repo = tmp / "detached";
        Put(repo / ".git" / "HEAD", kB + "\n");
        Check(CheckExeDir("c97643a", repo).state == State::Current, "detached HEAD (a sha)");
    }
    {
        const fs::path main = tmp / "wt-main";
        Put(main / ".git" / "packed-refs", kA + " refs/heads/claude/x\n");
        Put(main / ".git" / "HEAD", "ref: refs/heads/master\n");
        const fs::path wtGit = main / ".git" / "worktrees" / "x";
        Put(wtGit / "HEAD", "ref: refs/heads/claude/x\n");
        Put(wtGit / "commondir", "../..\n");
        const fs::path wt = tmp / "wt";
        Put(wt / ".git", "gitdir: " + wtGit.string() + "\n");
        Check(CheckExeDir("6b25116", wt).state == State::Current, "a worktree's .git file and commondir");
    }

    printf("\n3. Unknown never warns\n");
    {
        const fs::path lone = tmp / "no-git" / "build" / "Release";
        fs::create_directories(lone);
        const Result r = CheckExeDir("6b25116", lone);
        Check(r.state == State::Unknown, "no checkout above the exe", r.why);
        Check(Notice(r, false).empty() && std::wstring(TitleTag(r)).empty(), "and says nothing");
    }
    {
        const fs::path repo = tmp / "badref";
        Put(repo / ".git" / "HEAD", "ref: refs/heads/gone\n");
        const Result r = CheckExeDir("6b25116", repo);
        Check(r.state == State::Unknown && r.why.find("gone") != std::string::npos,
              "an unresolvable ref is unknown and says which", r.why);
    }

    printf("\n4. What the owner reads\n");
    {
        const Result s = Compare("c97643a", kA);
        const std::wstring hw = Notice(s, false), emu = Notice(s, true);
        Check(hw.find(L"launch_hardware.bat") != std::wstring::npos, "hardware build points at launch_hardware.bat");
        Check(emu.find(L"launch_emulator.bat") != std::wstring::npos, "emulator build points at launch_emulator.bat");
        Check(hw.find(L"c97643a") != std::wstring::npos && hw.find(L"6b25116") != std::wstring::npos,
              "the notice names both commits");
        Check(std::wstring(TitleTag(s)).find(L"OUT OF DATE") != std::wstring::npos, "the title bar says it");
        Check(Notice(Compare("6b25116", kA), false).empty(), "a current exe says nothing");
    }

    fs::remove_all(tmp, ec);
    printf("\n%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
