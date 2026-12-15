#pragma once
// ============================================================
// Version.h — build identification for RadukCapture
//
// The title bar shows the version together with the compile timestamp
// of main.cpp, so a stale exe (launched from the wrong build dir, or
// run before a rebuild finished) is immediately obvious.
//
// ── How it moves (from 2026-12-05) ──────────────────────────
//
//   PATCH  is not written anywhere. CMake counts it from git when it
//          configures: the number of commits on master's first-parent
//          line, minus RADUK_PATCH_ZERO_COUNT below. Every merge to
//          master adds one first-parent commit, so every merged pull
//          request still gets its own, higher number (the owner's rule
//          of 2026-11-12, "PATCH moves with every pull request"), but
//          no pull request edits a version line. Until 3.3.172 each PR
//          bumped a literal here, every merge then conflicted every
//          other open PR on this file, and each one had to sit through
//          the two-hour Windows CI again.
//   MINOR  a release milestone: 3.4 reliability, 3.5 planetary, 3.6
//          hardware, 3.7 science, then 4.0 (ROADMAP-Next.md). To cut
//          one, raise RADUK_VERSION_MINOR and set RADUK_PATCH_ZERO_COUNT
//          to master's first-parent count at that moment, so the PR that
//          cuts it becomes x.y.1 when it merges. `python tools/app_version.py
//          --zero-count` prints the value to use.
//   MAJOR  and a git tag (vMAJOR.MINOR): the owner's call, at a release.
//
// A build that is not master gets a tag after the number, shown in the
// title bar and the log: "+3.ab12cd3" is three commits past the master
// build it is numbered from (a branch from try_branch.bat, or a pull
// request's CI build), "+nogit" or "+shallow" means git could not count
// (a zip download, a depth-1 clone) and PATCH reads 0. Records that
// compare versions (sky sessions, confirmations) keep the plain number.
//
// tools/app_version.py computes the same number for the Python tools
// (wiki publish stamp); CI checks the two agree.
// ============================================================

#define RADUK_VERSION_MAJOR     3
#define RADUK_VERSION_MINOR     4
// master's first-parent commit count when PATCH was 0. At the switch master
// had 436 (3.3.173, the last written by hand), so counting starts above it:
// 436 - 263 = 173, and this switch itself merged as 3.3.174. Release 3.4 was
// cut with master at 516 (3.3.253), so the cut itself merges as 3.4.1.
#define RADUK_PATCH_ZERO_COUNT  516

// CMake writes RadukBuildVersion.h (in the build directory) with
// RADUK_VERSION_PATCH, RADUK_VERSION_A/_W, RADUK_BUILD_A/_W and
// RADUK_COMMIT_A. Without it (a compile outside CMake), PATCH is 0 and
// the tag says so.
#if __has_include("RadukBuildVersion.h")
#include "RadukBuildVersion.h"
#else
#define RADUK_VSTR2_(x) #x
#define RADUK_VSTR_(x)  RADUK_VSTR2_(x)
#define RADUK_VERSION_PATCH 0
#define RADUK_VERSION_A  RADUK_VSTR_(RADUK_VERSION_MAJOR) "." RADUK_VSTR_(RADUK_VERSION_MINOR) ".0"
#define RADUK_VERSION_W  L"" RADUK_VERSION_A
#define RADUK_BUILD_A    "+nocmake"
#define RADUK_BUILD_W    L"+nocmake"
#define RADUK_COMMIT_A   "unknown"
#endif

// Release plan A2 (docs/Release-Plan-Alpha-Beta.md): the stage, kept apart
// from the number. The title bar, the log's first line and every REPORT
// say it, so a screenshot or a report always says what it came from. The
// number keeps its rules (PATCH per merge, only upward); "beta" when the
// project opens to testers.
#define RADUK_STAGE_W    L"alpha"
#define RADUK_STAGE       "alpha"
