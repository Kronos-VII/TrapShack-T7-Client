@echo off
setlocal EnableDelayedExpansion
rem Builds TrapShack and publishes it as a download on GitHub.
rem   release.bat            next version by itself: 1.0.0, 1.0.1, 1.0.2 ...
rem   release.bat 2.0.0      uses that version instead
rem   release.bat --dry-run  builds and checks, publishes nothing

cd /d "%~dp0"
title TrapShack release
set "REPO=Kronos-VII/TrapShack-T7-Client"
set "APP=TrapShack T7 Client.exe"
set "TAG="
set "TAGGED="
set "DRY="
set "VERSION=%~1"
if /i "%~1"=="--dry-run" (
  set "DRY=1"
  set "VERSION="
)
if /i "%~2"=="--dry-run" set "DRY=1"

where gh >nul 2>nul
if errorlevel 1 (
  echo ERROR: GitHub CLI is missing: https://cli.github.com
  goto :failed
)
gh auth status >nul 2>nul
if errorlevel 1 (
  echo ERROR: You are not signed in to GitHub. Run: gh auth login
  goto :failed
)

set "BRANCH="
for /f "delims=" %%i in ('git branch --show-current') do set "BRANCH=%%i"
if not "%BRANCH%"=="main" (
  echo ERROR: Releases are made from main, but you are on "%BRANCH%".
  goto :failed
)
set "CHANGED="
for /f "delims=" %%i in ('git status --porcelain') do set "CHANGED=1"
if defined CHANGED (
  echo ERROR: You have changes that are not on GitHub yet. Run push.bat first.
  goto :failed
)
git fetch --quiet --tags origin || goto :failed
set "BEHIND="
for /f "delims=" %%i in ('git rev-list HEAD..origin/main') do set "BEHIND=1"
if defined BEHIND (
  echo ERROR: GitHub has newer changes. Run push.bat first.
  goto :failed
)

rem One higher than the last release, or 1.0.0 for the first.
if not defined VERSION (
  set "VERSION=1.0.0"
  for /f "tokens=1-3 delims=v." %%a in ('git tag --list "v*.*.*" --sort=v:refname') do (
    set /a "NEXT=%%c+1"
    set "VERSION=%%a.%%b.!NEXT!"
  )
)
if /i "!VERSION:~0,1!"=="v" set "VERSION=!VERSION:~1!"
set "CHECK_VERSION=!VERSION!"
powershell -NoProfile -Command "if ($env:CHECK_VERSION -cnotmatch '\A\d+\.\d+\.\d+\z') { exit 1 }"
if errorlevel 1 (
  echo ERROR: The version has to be three numbers, like 1.0.0
  goto :failed
)
set "TAG=v!VERSION!"
echo Making release !TAG!
git rev-parse -q --verify "refs/tags/!TAG!" >nul
if not errorlevel 1 (
  echo ERROR: !TAG! already exists. Pick a higher version.
  goto :failed
)

rem The build reads its version from the tag.
git tag -a "!TAG!" -m "TrapShack T7 !TAG!" || goto :failed
set "TAGGED=1"
call "%~dp0build.bat" --no-pause || goto :failed

set "OUT=build\release"
if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%OUT%"
copy /y "%APP%" "%OUT%\%APP%" >nul || goto :failed
powershell -NoProfile -Command "(Get-FileHash 'build\release\TrapShack T7 Client.exe' -Algorithm SHA256).Hash.ToLower() + '  TrapShack.T7.Client.exe' | Set-Content -Encoding ascii 'build\release\SHA256.txt'" || goto :failed

if defined DRY (
  git tag -d "!TAG!" >nul
  echo.
  echo Dry run finished. !TAG! builds, and nothing was published.
  exit /b 0
)

git push --atomic origin main "refs/tags/!TAG!" || goto :failed
set "TAGGED="
rem GitHub turns the spaces of a file name into dots, so the page gets a label.
gh release create "!TAG!" "%OUT%\%APP%#%APP%" "%OUT%\SHA256.txt" --repo %REPO% --title "TrapShack T7 !TAG!" --notes-file docs\RELEASE-NOTES.md
if errorlevel 1 (
  echo.
  echo ERROR: The code and !TAG! are on GitHub, but the download is not.
  echo   Add build\release\%APP% here:
  echo     https://github.com/%REPO%/releases/new?tag=!TAG!
  goto :failed
)

echo.
echo Done. Send your friends this link:
echo https://github.com/%REPO%/releases/latest
pause
exit /b 0

:failed
if defined TAGGED git tag -d "!TAG!" >nul 2>nul
echo.
echo RELEASE FAILED. The reason is above.
if not defined DRY pause
exit /b 1
