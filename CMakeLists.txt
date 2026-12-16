# P5.5. The floor is 3.21, found by building, not guessed. Tested
# 2026-10-25 with MSVC 14.50 (VS 2026), both configurations:
#
#   3.16.9  builds, but WRONG: maps C++20 to /std:c++latest, which on
#           this compiler is a C++23 preview -- a different language
#           from the one every other build compiles. Below the floor.
#   3.21.0  builds, -std:c++20. The floor.
#   3.22.6  builds, -std:c++20.
#   4.1.2   builds (the CMake bundled with VS 2026, which the old 4.2
#           floor refused), with Ninja and the VS 18 2026 generator.
#   4.3.0   builds.
#
# "...4.2" is the policy ceiling: CMake 4.2 and newer behave exactly as
# they did when 4.2 was the floor. Checked: under 4.3 the generated
# build.ninja is byte-identical either way, in both configurations.
#
# Kitware's own CMake learned the "Visual Studio 18 2026" generator in
# 4.2, so 3.21 to 4.1 need -G Ninja (shipped with Visual Studio) unless
# they are VS's bundled build. build_all.bat uses the VS generator.
cmake_minimum_required(VERSION 3.21...4.2)

# ── Version — counted from git, MAJOR.MINOR from src/Version.h ─
#
# The title bar shows RADUK_VERSION_A together with main.cpp's compile
# timestamp, so a stale exe (wrong build dir, or run before a rebuild
# finished) is obvious at a glance. That only works if the number is
# current. It used to live in four hand-maintained places that drifted
# apart (1.1.9, 1.0.5, 1.0.8.0 twice); then in one hand-edited line in
# src/Version.h that every pull request bumped, which made every merge
# conflict every other open PR (2026-12-05).
#
# Now src/Version.h holds MAJOR, MINOR and RADUK_PATCH_ZERO_COUNT, and
# PATCH is master's first-parent commit count minus that. One merge adds
# one first-parent commit (squash or merge commit; a rebase merge adds
# one per commit, which still only moves the number up). master can not
# be force-pushed (the "Primary" ruleset), so a number never moves back
# or means two builds.
#
# The number is taken from the commit where HEAD meets origin/master. On
# master that is HEAD itself and the tag is empty. On a branch, or a pull
# request's merge commit in CI, the tag says how far past it HEAD is:
# "+2.ab12cd3". With no git, or a shallow clone, PATCH is 0 and the tag
# says why. tools/app_version.py implements the same rule; CI compares.
#
# The result is written to ${CMAKE_BINARY_DIR}/generated/RadukBuildVersion.h,
# which src/Version.h includes, and to the Win32 version resource
# (src/RadukCapture.rc.in). configure_file rewrites the header only when
# its text changes, so main.cpp (and its timestamp) recompiles exactly
# when the version does.

set(RADUK_VERSION_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/src/Version.h")
file(READ "${RADUK_VERSION_HEADER}" RADUK_VERSION_H_TEXT)
foreach(_part MAJOR MINOR)
    string(REGEX MATCH "#define[ \t]+RADUK_VERSION_${_part}[ \t]+([0-9]+)" _m "${RADUK_VERSION_H_TEXT}")
    if(NOT _m)
        message(FATAL_ERROR "Could not parse RADUK_VERSION_${_part} from ${RADUK_VERSION_HEADER}.")
    endif()
    set(RADUK_VERSION_${_part} "${CMAKE_MATCH_1}")
endforeach()
string(REGEX MATCH "#define[ \t]+RADUK_PATCH_ZERO_COUNT[ \t]+([0-9]+)" _m "${RADUK_VERSION_H_TEXT}")
if(NOT _m)
    message(FATAL_ERROR "Could not parse RADUK_PATCH_ZERO_COUNT from ${RADUK_VERSION_HEADER}.")
endif()
set(RADUK_PATCH_ZERO_COUNT "${CMAKE_MATCH_1}")

set(RADUK_VERSION_PATCH 0)
set(RADUK_BUILD_TAG "+nogit")
set(RADUK_COMMIT "unknown")
find_program(RADUK_GIT git HINTS "C:/Program Files/Git/cmd")
if(RADUK_GIT AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    macro(_raduk_git out)
        execute_process(COMMAND "${RADUK_GIT}" ${ARGN}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE ${out} ERROR_QUIET RESULT_VARIABLE _rc
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(NOT _rc EQUAL 0)
            set(${out} "")
        endif()
    endmacro()
    _raduk_git(RADUK_COMMIT rev-parse --short=7 HEAD)
    _raduk_git(_shallow rev-parse --is-shallow-repository)
    if(RADUK_COMMIT STREQUAL "")
        set(RADUK_COMMIT "unknown")
    elseif(_shallow STREQUAL "true")
        set(RADUK_BUILD_TAG "+shallow")
    else()
        _raduk_git(_base merge-base HEAD origin/master)
        if(_base STREQUAL "")
            set(_base HEAD)       # no origin/master: count HEAD itself
        endif()
        _raduk_git(_count rev-list --count --first-parent ${_base})
        _raduk_git(_ahead rev-list --count --first-parent ${_base}..HEAD)
        if(_count MATCHES "^[0-9]+$" AND NOT _count LESS RADUK_PATCH_ZERO_COUNT)
            math(EXPR RADUK_VERSION_PATCH "${_count} - ${RADUK_PATCH_ZERO_COUNT}")
            if(_ahead MATCHES "^[0-9]+$" AND _ahead GREATER 0)
                set(RADUK_BUILD_TAG "+${_ahead}.${RADUK_COMMIT}")
            else()
                set(RADUK_BUILD_TAG "")
            endif()
        else()
            set(RADUK_BUILD_TAG "+nocount")
        endif()
    endif()
    # Re-run configure when HEAD moves (commit, checkout, pull, merge) or
    # origin/master does (fetch), so an IDE build follows without a manual
    # re-configure. build_all.bat configures on every run anyway.
    _raduk_git(_head_log rev-parse --git-path logs/HEAD)
    _raduk_git(_om_log rev-parse --git-path logs/refs/remotes/origin/master)
    foreach(_f IN ITEMS "${_head_log}" "${_om_log}")
        if(NOT _f STREQUAL "")
            if(NOT IS_ABSOLUTE "${_f}")
                set(_f "${CMAKE_CURRENT_SOURCE_DIR}/${_f}")
            endif()
            if(EXISTS "${_f}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_f}")
            endif()
        endif()
    endforeach()
endif()
set(RADUK_VERSION "${RADUK_VERSION_MAJOR}.${RADUK_VERSION_MINOR}.${RADUK_VERSION_PATCH}")

project(RadukCapture VERSION ${RADUK_VERSION} LANGUAGES CXX)

message(STATUS "RadukCapture version ${RADUK_VERSION}${RADUK_BUILD_TAG} (commit ${RADUK_COMMIT})")

set(RADUK_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(WRITE "${RADUK_GENERATED_DIR}/RadukBuildVersion.h.in"
"#pragma once
// GENERATED by CMakeLists.txt at configure time -- do not edit. See src/Version.h.
#define RADUK_VERSION_PATCH @RADUK_VERSION_PATCH@
#define RADUK_VERSION_A \"@RADUK_VERSION@\"
#define RADUK_VERSION_W L\"@RADUK_VERSION@\"
#define RADUK_BUILD_A   \"@RADUK_BUILD_TAG@\"
#define RADUK_BUILD_W  L\"@RADUK_BUILD_TAG@\"
#define RADUK_COMMIT_A  \"@RADUK_COMMIT@\"
")
configure_file("${RADUK_GENERATED_DIR}/RadukBuildVersion.h.in"
               "${RADUK_GENERATED_DIR}/RadukBuildVersion.h" @ONLY)
# One line CI compares with tools/app_version.py.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/RadukVersion.txt" "${RADUK_VERSION}${RADUK_BUILD_TAG}\n")

# Editing Version.h (a MINOR cut) must re-run configure too.
set_property(DIRECTORY APPEND
    PROPERTY CMAKE_CONFIGURE_DEPENDS "${RADUK_VERSION_HEADER}")

# ── Win32 version resource, generated ─────────────────────────
set(RADUK_RC_IN        "${CMAKE_CURRENT_SOURCE_DIR}/src/RadukCapture.rc.in")
set(RADUK_RC_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/RadukCapture.rc")
set(RADUK_ICON_PATH    "${CMAKE_CURRENT_SOURCE_DIR}/assets/RadukCapture.ico")
set(RADUK_FONT_DIR     "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts")
set(RADUK_DASHBOARD_PATH "${CMAKE_CURRENT_SOURCE_DIR}/RadukCaptureDashboard.html")
set(RADUK_VERSION_COMMA
    "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
set(RADUK_VERSION_DOT
    "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0")
configure_file("${RADUK_RC_IN}" "${RADUK_RC_GENERATED}" @ONLY)
# The resource compiler does not see files named by RCDATA as inputs, so
# editing the dashboard or a font would not rebuild the resource and the
# exe would carry the old copy. Name them.
set_source_files_properties("${RADUK_RC_GENERATED}" PROPERTIES OBJECT_DEPENDS
    "${RADUK_DASHBOARD_PATH};${RADUK_ICON_PATH};${RADUK_FONT_DIR}/BarlowCondensed-Regular.ttf;${RADUK_FONT_DIR}/BarlowCondensed-Bold.ttf;${RADUK_FONT_DIR}/SpaceMono-Regular.ttf;${RADUK_FONT_DIR}/SpaceMono-Bold.ttf")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Emulator mode ──────────────────────────────────────────────
option(RADUK_EMULATOR "Build in emulator mode — no hardware or SDK DLLs required" OFF)

if(RADUK_EMULATOR)
    message(STATUS "*** RADUK_EMULATOR ON — emulator build ***")
else()
    message(STATUS "Hardware build — requires ASI SDK, EAF SDK, camera, EAF, mount")
endif()

# ── SDK libraries (hardware mode only) ────────────────────────

if(NOT RADUK_EMULATOR)
    set(ASI_SDK_DIR "${CMAKE_SOURCE_DIR}/external/ASI_SDK")
    add_library(ASI_SDK SHARED IMPORTED)
    set_target_properties(ASI_SDK PROPERTIES
        IMPORTED_LOCATION "${ASI_SDK_DIR}/lib/x64/ASICamera2.dll"
        IMPORTED_IMPLIB   "${ASI_SDK_DIR}/lib/x64/ASICamera2.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${ASI_SDK_DIR}/include"
    )

    set(EAF_SDK_DIR "${CMAKE_SOURCE_DIR}/external/EAF_SDK")
    add_library(EAF_SDK SHARED IMPORTED)
    set_target_properties(EAF_SDK PROPERTIES
        IMPORTED_LOCATION "${EAF_SDK_DIR}/lib/x64/EAF_focuser.dll"
        IMPORTED_IMPLIB   "${EAF_SDK_DIR}/lib/x64/EAF_focuser.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${EAF_SDK_DIR}/include"
    )
endif()

# ── Source files ───────────────────────────────────────────────

if(RADUK_EMULATOR)
    set(DEVICE_SOURCES)
else()
    set(DEVICE_SOURCES
        src/core/ASICamera.cpp
        src/core/EAFFocuser.cpp
        src/core/NexStarMount.cpp
    )
endif()

add_executable(RadukCapture WIN32
    src/main.cpp

    # Win32 resources — application icon + version info (Phase 44).
    # Generated from src/RadukCapture.rc.in with the version from
    # src/Version.h; see the version block at the top of this file.
    ${RADUK_RC_GENERATED}

    # Core
    ${DEVICE_SOURCES}
    src/core/CaptureThread.cpp
    src/core/CaptureManager.cpp
    src/core/SERWriter.cpp
    src/core/FITSWriter.cpp
    src/core/AVIWriter.cpp
    src/core/WriteBuffer.cpp
    src/core/FrameAnalyzer.cpp
    src/core/ADCAlignment.cpp
    src/core/CentroidTracker.cpp
    src/core/USBTrafficManager.cpp

    # GUI
    src/gui/Window.cpp
    src/gui/PreviewRenderer.cpp
    src/gui/ControlPanel.cpp

    # Net
    src/net/WebSocketServer.cpp
    src/net/APEXTelemetry.cpp
    src/net/PreviewStreamer.cpp
)

# 2026-11-28: fits2ser, phemu_lightcurve, ser_drop_audit and focus_replay
# are no longer separate executables. Their code is core/ToolRunner.h, run
# by RadukCapture.exe from the TOOLS button or as
# RadukCapture.exe --tool <name> [args] (the owner: everything launches
# from RadukCapture.exe).

# ── Include directories ────────────────────────────────────────

target_include_directories(RadukCapture PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/core
    ${RADUK_GENERATED_DIR}      # RadukBuildVersion.h, see the version block
)

if(NOT RADUK_EMULATOR)
    target_include_directories(RadukCapture PRIVATE
        ${ASI_SDK_DIR}/include
        ${EAF_SDK_DIR}/include
    )
endif()

# ── Preprocessor defines ──────────────────────────────────────

# Force MSVC to read source files as UTF-8 — prevents Â× and Â· corruption
# of Unicode characters in string literals when system codepage is not UTF-8.
if(MSVC)
    target_compile_options(RadukCapture PRIVATE /utf-8)
    # 2026-11-17: main.cpp passed the default object file's 65,279
    # sections in the emulator build (C1128) once phase 163's night plan
    # and the camera replug landed together. /bigobj lifts the limit to
    # about 4 billion; it changes nothing at run time.
    target_compile_options(RadukCapture PRIVATE /bigobj)
    # 2026-11-09: a PDB for Release too, so the crash handler
    # (core/CrashDiag.h) can name the function that threw. Linker /DEBUG
    # only: it writes function names at no cost to the compiler. /Zi was
    # tried first, for line numbers, and the extra compiler memory put
    # the owner's machine out of heap (C1060, "paging file is too small")
    # on both builds. /OPT:REF,ICF keep the exe as lean as without /DEBUG.
    target_link_options(RadukCapture PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
    # The generated resource names the icon by absolute path, so this is no
    # longer required for it. Kept so a hand-written .rc added later can
    # still use a project-relative path.
    set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} /I \"${CMAKE_SOURCE_DIR}\"")
endif()

if(RADUK_EMULATOR)
    target_compile_definitions(RadukCapture PRIVATE RADUK_EMULATOR)
endif()

# ── Link libraries ─────────────────────────────────────────────

if(RADUK_EMULATOR)
    target_link_libraries(RadukCapture PRIVATE
        d2d1 dwrite d3d11 dxgi d3dcompiler windowscodecs shell32
        ws2_32 winhttp windowsapp Shcore dwmapi
        cfgmgr32 setupapi   # phase 197.0: USB telemetry
    )
else()
    target_link_libraries(RadukCapture PRIVATE
        ASI_SDK EAF_SDK
        d2d1 dwrite d3d11 dxgi d3dcompiler windowscodecs shell32
        ws2_32 winhttp windowsapp ole32 oleaut32 advapi32 uxtheme Shcore dwmapi
        cfgmgr32 setupapi   # phase 197.0: USB telemetry
    )
endif()

# ── DLL copy (hardware mode only) ─────────────────────────────

if(NOT RADUK_EMULATOR)
    add_custom_command(TARGET RadukCapture POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ASI_SDK_DIR}/lib/x64/ASICamera2.dll"
            "$<TARGET_FILE_DIR:RadukCapture>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EAF_SDK_DIR}/lib/x64/EAF_focuser.dll"
            "$<TARGET_FILE_DIR:RadukCapture>"
    )
endif()

# ── Help file (both builds) ────────────────────────────────────
# AIContextBuilder loads RadukCapture-Help.md as the AI assistant's whole
# app reference, looking next to the exe first and only then in the current
# directory. Without this copy, launching the exe from anywhere other than
# the project root left the assistant with
# "(Help file not found — limited app reference available)" — it answered
# anyway, just without knowing anything about the application.

# A POST_BUILD step on the exe only fires when the exe RELINKS, so
# editing the help alone left the deployed copies stale - and those
# are the ones the assistant actually reads. A custom target with ALL
# runs on every build regardless of whether any source changed.
add_custom_target(copy_help ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/RadukCapture-Help.md"
        "$<TARGET_FILE_DIR:RadukCapture>"
    DEPENDS "${CMAKE_SOURCE_DIR}/RadukCapture-Help.md"
    COMMENT "Copying help file (AI assistant app reference) next to the exe"
)
add_dependencies(copy_help RadukCapture)

# ── sqlite3.dll (both builds) ──────────────────────────────────
#
# Phase 92a. ObjectKnowledgeDB loads SQLite at runtime with
# LoadLibrary and returns gracefully when the DLL is absent, which is
# correct behaviour and is also why this went unnoticed for months:
# the 2.4 MB object_knowledge.db built in March has never once been
# readable by the running app. The object info panel fell back to
# "basic ephemeris only" every time it opened and the AI assistant's
# knowledge lookups returned empty strings, silently, in both cases.
#
# BOTH builds, unlike the camera and focuser SDKs above. The emulator
# build is where bench work happens and the knowledge base has nothing
# to do with whether a camera is attached.
#
# SQLite is public domain, so shipping the binary alongside the SDK
# DLLs carries no licence obligation.
add_custom_target(copy_sqlite ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/external/sqlite3/lib/x64/sqlite3.dll"
        "$<TARGET_FILE_DIR:RadukCapture>"
    DEPENDS "${CMAKE_SOURCE_DIR}/external/sqlite3/lib/x64/sqlite3.dll"
    COMMENT "Copying sqlite3.dll (object knowledge database) next to the exe"
)
add_dependencies(copy_sqlite RadukCapture)

# ── Object knowledge database (both builds) ────────────────────
#
# With DataRoot unset and no D:\RadukCapture, the data root is the
# directory holding the exe (src/core/Paths.h), so the object panel and
# the assistant look for data\object_knowledge.db there. Without this
# copy a fresh clone never had one: the panel fell back to ephemeris
# only. The app creates captures, logs and profiles itself at runtime.
#
# This step used to create D:/RadukCapture/{captures,logs,profiles}.
# On a machine with no D: drive that failed the build, and where it
# succeeded it created the very folder Paths.h treats as "the original
# rig", so every later run wrote there instead of beside the exe.
add_custom_target(copy_knowledge_db ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RadukCapture>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/data/object_knowledge.db"
        "$<TARGET_FILE_DIR:RadukCapture>/data"
    DEPENDS "${CMAKE_SOURCE_DIR}/data/object_knowledge.db"
    COMMENT "Copying object_knowledge.db next to the exe"
)
add_dependencies(copy_knowledge_db RadukCapture)

# Phase 162d: the Moon map's local data. The LRO WAC albedo map (NASA SVS
# CGI Moon Kit) and the IAU/USGS lunar gazetteer; data/SOURCE-moon.txt
# says where each came from. Found at run time through Paths::Data().
add_custom_target(copy_moon_data ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RadukCapture>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/data/moon_wac_4k.png"
        "${CMAKE_SOURCE_DIR}/data/moon_gazetteer.csv"
        "$<TARGET_FILE_DIR:RadukCapture>/data"
    DEPENDS "${CMAKE_SOURCE_DIR}/data/moon_wac_4k.png" "${CMAKE_SOURCE_DIR}/data/moon_gazetteer.csv"
    COMMENT "Copying the Moon map's data next to the exe"
)
add_dependencies(copy_moon_data RadukCapture)
