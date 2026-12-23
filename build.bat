@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title DualPC Audio Bridge - x64 Release build
echo.
echo === DualPC Audio Bridge - x64 Release ===
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSROOT="
if exist "%VSWHERE%" for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT (
    echo ERROR: Visual Studio C++ Build Tools not found.
    echo Install "Desktop development with C++", including MSVC x64 and Windows SDK.
    echo https://visualstudio.microsoft.com/downloads/
    echo.
    pause
    exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto :fail
where cl.exe >nul 2>&1
if errorlevel 1 goto :fail
if not exist build mkdir build
if not exist dist mkdir dist
echo Building native Windows x64 executable...
rc /nologo /I src /fo "build\bridge.res" "src\bridge.rc" >"build\build.log" 2>&1
if errorlevel 1 goto :compilefail
cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE /DWINVER=0x0A00 /D_WIN32_WINNT=0x0A00 /Fo"build\\" /Fe"dist\DualPC-Audio-Bridge.exe" src\main.cpp src\engine.cpp "build\bridge.res" /link /SUBSYSTEM:WINDOWS /MACHINE:X64 /MANIFEST:EMBED /MANIFESTINPUT:src\bridge.manifest user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib avrt.lib advapi32.lib propsys.lib dwmapi.lib >>"build\build.log" 2>&1
if errorlevel 1 goto :compilefail
echo.
echo SUCCESS: dist\DualPC-Audio-Bridge.exe
echo.
type "build\build.log"
echo.
pause
exit /b 0
:compilefail
echo.
echo BUILD FAILED. Please send build\build.log to the developer.
type "build\build.log"
pause
exit /b 1
:fail
echo.
echo ERROR: Could not initialize the x64 compiler environment.
echo Open Visual Studio Installer and check the C++ workload.
pause
exit /b 1
