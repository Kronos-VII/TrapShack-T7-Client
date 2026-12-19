@echo off
setlocal
rem Builds TrapShack and puts the finished program in this folder.
rem   build.bat            build, test, wait for a key
rem   build.bat --no-pause for use from other scripts

cd /d "%~dp0"
set "APP=TrapShack T7 Client.exe"
set "TITLE_TEXT=TrapShack build"
title %TITLE_TEXT%
set "FAILED="

rem Tools kept next to the project win over installed ones.
if exist ".tools\llvm\bin\clang.exe" set "PATH=%~dp0.tools\llvm\bin;%PATH%"
if exist ".tools\bin\premake5.exe" set "PATH=%~dp0.tools\bin;%PATH%"

call :need git "Git: https://git-scm.com/downloads"
call :need premake5 "Premake 5: https://premake.github.io/download"
call :need ninja "Ninja: https://github.com/ninja-build/ninja/releases"
call :need clang "LLVM with clang: https://github.com/llvm/llvm-project/releases"
if defined FAILED goto :failed

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSROOT="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT (
  echo ERROR: Visual Studio C++ build tools were not found.
  echo   Install "Desktop development with C++": https://visualstudio.microsoft.com/downloads/
  goto :failed
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :failed

if not exist "deps\minhook\include" (
  echo Downloading the libraries TrapShack uses...
  git submodule update --init --recursive || goto :failed
)

echo.
echo [1/3] Building...
premake5 ninja >nul || goto :failed
ninja -C build bin/x64/Release/tests.exe bin/x64/Release/trapshack.exe || goto :failed

echo.
echo [2/3] Testing...
build\bin\x64\Release\tests.exe || goto :failed

echo.
echo [3/3] Copying %APP% here...
copy /y "build\bin\x64\Release\trapshack.exe" "%APP%" >nul
if errorlevel 1 (
  echo ERROR: %APP% is in use. Close TrapShack and try again.
  goto :failed
)

echo.
rem Its name before 1.0.2. Two copies side by side only confuse.
if exist "trapshack.exe" del /q "trapshack.exe" 2>nul
echo Done: %~dp0%APP%
if /i not "%~1"=="--no-pause" pause
exit /b 0

:need
where %1 >nul 2>nul && exit /b 0
echo ERROR: Missing %~2
set "FAILED=1"
exit /b 0

:failed
echo.
echo BUILD FAILED. The reason is above.
if /i not "%~1"=="--no-pause" pause
exit /b 1
