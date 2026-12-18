@echo off
setlocal
rem Saves your changes and uploads them to GitHub.
rem   push.bat                 asks what you changed
rem   push.bat "what changed"  uses that text

rem Read before delayed expansion, which would eat any "!" in it.
set "MESSAGE=%~1"
setlocal EnableDelayedExpansion
cd /d "%~dp0"
title TrapShack push
set "BRANCH="
for /f "delims=" %%i in ('git branch --show-current') do set "BRANCH=%%i"
if not defined BRANCH (
  echo ERROR: This folder is not on a branch. Run: git switch main
  goto :failed
)

set "CHANGED="
for /f "delims=" %%i in ('git status --porcelain') do set "CHANGED=1"
if not defined CHANGED goto :upload

echo These files changed:
echo.
git status --short
echo.
echo The GitHub repository is public, so everyone can see what you push.
echo.
if not defined MESSAGE set /p "MESSAGE=What did you change? (empty = cancel) "
if not defined MESSAGE (
  echo Cancelled, nothing was changed.
  goto :done
)
set "MESSAGE=!MESSAGE:"='!"

git add -A || goto :failed
git commit -m "!MESSAGE!" || goto :failed

:upload
git ls-remote --exit-code --heads origin "%BRANCH%" >nul 2>nul
if not errorlevel 1 (
  echo.
  echo Getting changes from GitHub...
  git pull --rebase origin "%BRANCH%" || goto :conflict
)
echo.
echo Uploading...
git push -u origin "%BRANCH%" || goto :failed

echo.
echo Done: https://github.com/Kronos-VII/TrapShack-T7-Client
:done
if "%~1"=="" pause
exit /b 0

:conflict
git rebase --abort >nul 2>nul
echo.
echo ERROR: GitHub has changes that clash with yours. Your work is saved here,
echo     but it was not uploaded. Merge the two, then run push.bat again.
:failed
echo.
echo PUSH FAILED. The reason is above.
if "%~1"=="" pause
exit /b 1
