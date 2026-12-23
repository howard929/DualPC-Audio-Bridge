@echo off
setlocal EnableExtensions
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSROOT="
if exist "%VSWHERE%" for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT (
  echo MSVC not found. Run build.bat setup instructions first.
  pause
  exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /Fo"build\\" /Fe"build\dsp-test.exe" tests\dsp_test.cpp
if errorlevel 1 (
  pause
  exit /b 1
)
build\dsp-test.exe
if errorlevel 1 (
  pause
  exit /b 1
)
cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /Fo"build\\" /Fe"build\panel-test.exe" tests\panel_test.cpp
if errorlevel 1 (
  pause
  exit /b 1
)
build\panel-test.exe
set "RESULT=%ERRORLEVEL%"
pause
exit /b %RESULT%
