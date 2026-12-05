@echo off
REM publish-wiki.bat - publish wiki\*.md to the GitHub wiki.
REM
REM The GitHub wiki is a SEPARATE git repository (<repo>.wiki.git) with no
REM REST API, so publishing is a clone, copy, commit, push. This script is
REM the Windows entry point; publish-wiki.sh is the same thing for bash.
REM
REM Usage, from anywhere:
REM   wiki\publish-wiki.bat             publish
REM   wiki\publish-wiki.bat --dry-run   show what would change, push nothing
REM   wiki\publish-wiki.bat --no-prompt never ask for credentials; fail instead
REM                                     (use this from Claude Code or any
REM                                     captured, non-interactive shell)
REM
REM The wiki must already exist. If it has never been initialised, create one
REM page through the web UI first:
REM   https://github.com/Maligzar/RadukCapture/wiki
REM
REM Override the target with WIKI_REPO or WIKI_URL.

setlocal

REM Nothing here may stop and wait for the keyboard, and nothing may take
REM over the console:
REM   - git diff --stat on an interactive console starts the pager (less),
REM     which waits at a ":" prompt and, if interrupted with Ctrl+C, leaves
REM     the cmd window in a broken state. Every git call below that can page
REM     uses --no-pager.
REM   - git asks for a username and password on the terminal when it has no
REM     stored credentials. In a captured shell that waits forever, so the
REM     terminal prompt is always off: a missing credential is an error.
set GIT_TERMINAL_PROMPT=0
set GIT_PAGER=
set PAGER=

if "%WIKI_REPO%"=="" set WIKI_REPO=Maligzar/RadukCapture
if "%WIKI_URL%"==""  set WIKI_URL=https://github.com/%WIKI_REPO%.wiki.git

REM %~dp0 is guaranteed to end with a backslash, so strip it unconditionally
REM rather than testing for it -- the "\" literal that test needs is a cmd
REM parser hazard, and the test buys nothing.
set SRC=%~dp0
set SRC=%SRC:~0,-1%

set DRYRUN=
set NOPROMPT=
:args
if "%~1"=="" goto :argsdone
if /I "%~1"=="--dry-run"   set DRYRUN=1& shift & goto :args
if /I "%~1"=="--no-prompt" set NOPROMPT=1& shift & goto :args
echo ERROR: unknown option %1
echo        usage: wiki\publish-wiki.bat [--dry-run] [--no-prompt]
endlocal
exit /b 2
:argsdone

REM Git Credential Manager can still open a sign-in window. That is fine at
REM a desk, but a captured session cannot answer it, so --no-prompt turns it
REM off and a push without stored credentials fails at once.
if defined NOPROMPT set GCM_INTERACTIVE=never

REM The same checks CI runs. A broken link or a stale page is not published.
echo ==^> Checking the wiki source
python "%SRC%\..\tools\wiki_check.py" --check
if errorlevel 1 goto :checkfailed

set WORK=%TEMP%\raduk-wiki-%RANDOM%%RANDOM%
if exist "%WORK%" rmdir /S /Q "%WORK%"

echo ==^> Cloning %WIKI_URL%
git clone --quiet "%WIKI_URL%" "%WORK%"
if errorlevel 1 goto :clonefailed

echo ==^> Copying pages

REM Remove pages the wiki has that wiki\ no longer defines, so a rename here
REM does not leave an orphan page behind.
for %%F in ("%WORK%\*.md") do (
    if not exist "%SRC%\%%~nxF" (
        echo     - removing stale page: %%~nxF
        git -C "%WORK%" rm --quiet -- "%%~nxF"
    )
)

REM README.md documents the wiki source directory; it is not a wiki page.
for %%F in ("%SRC%\*.md") do (
    if /I not "%%~nxF"=="README.md" copy /Y "%%F" "%WORK%\%%~nxF" >nul
)

REM Pictures for the Screenshots page, with the same stale-file rule.
for %%F in ("%WORK%\images\*.png") do (
    if not exist "%SRC%\images\%%~nxF" (
        echo     - removing stale picture: images/%%~nxF
        git -C "%WORK%" rm --quiet -- "images/%%~nxF"
    )
)
if exist "%SRC%\images\*.png" (
    if not exist "%WORK%\images" mkdir "%WORK%\images"
    copy /Y "%SRC%\images\*.png" "%WORK%\images\" >nul
)

REM Pin source links to the commit being published and stamp the footer.
python "%SRC%\..\tools\wiki_check.py" --stage "%WORK%"
if errorlevel 1 goto :failed

git -C "%WORK%" add -A
if errorlevel 1 goto :failed

git --no-pager -C "%WORK%" diff --cached --quiet
if errorlevel 1 goto :haschanges
echo ==^> No changes; wiki is already up to date.
goto :cleanup

:haschanges
echo ==^> Changes to publish:
git --no-pager -C "%WORK%" diff --cached --stat

if defined DRYRUN (
    echo ==^> Dry run; nothing pushed.
    goto :cleanup
)

git -C "%WORK%" -c user.name=wiki-publish -c user.email=wiki-publish@localhost commit --quiet -m "Publish wiki from wiki/"
if errorlevel 1 goto :failed

echo ==^> Pushing
git -C "%WORK%" push --quiet origin HEAD
if errorlevel 1 goto :pushfailed

echo ==^> Done: https://github.com/%WIKI_REPO%/wiki
goto :cleanup

:checkfailed
echo.
echo ERROR: the wiki check failed (above). Fix the pages, or run
echo        python tools\wiki_check.py --write if Screenshots.md is stale.
endlocal
exit /b 1

:clonefailed
echo.
echo ERROR: could not clone the wiki repository.
echo        If the wiki has never been initialised, create one page here first:
echo        https://github.com/%WIKI_REPO%/wiki
goto :cleanupfail

:pushfailed
echo.
echo ERROR: the push was refused or needed credentials it could not ask for.
echo        Sign in once from a normal cmd window (git credential manager will
echo        open a browser), or run: gh auth login  then  gh auth setup-git
echo        Then run wiki\publish-wiki.bat again.
goto :cleanupfail

:failed
echo.
echo ERROR: publishing failed. The working clone is left at:
echo        %WORK%
endlocal
exit /b 1

:cleanup
if exist "%WORK%" rmdir /S /Q "%WORK%"
endlocal
exit /b 0

:cleanupfail
if exist "%WORK%" rmdir /S /Q "%WORK%"
endlocal
exit /b 1
