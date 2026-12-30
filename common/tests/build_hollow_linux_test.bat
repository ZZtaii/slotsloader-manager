@echo off
rem common\tests\build_hollow_linux_test.bat -- builds and runs hollow_linux_test.exe (common\hollow_file.hpp, the Linux side) into build\common_tests\
rem Windows checks little: run the .exe under Wine or Proton with an empty folder. Smart App Control can refuse a fresh test build: run it again.
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
if not exist ..\..\build\common_tests mkdir ..\..\build\common_tests
cl /nologo /utf-8 /std:c++20 /EHa /O2 /W4 /Fo..\..\build\common_tests\ /Fe..\..\build\common_tests\hollow_linux_test.exe hollow_linux_test.cpp
if errorlevel 1 exit /b 1
if not exist ..\..\build\common_tests\hollow_linux mkdir ..\..\build\common_tests\hollow_linux
..\..\build\common_tests\hollow_linux_test.exe "%CD%\..\..\build\common_tests\hollow_linux"
exit /b %errorlevel%
