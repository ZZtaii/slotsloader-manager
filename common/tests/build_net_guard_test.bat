@echo off
rem common\tests\build_net_guard_test.bat -- builds and runs net_guard_test.exe (common\net_guard.hpp, net_json.hpp) into build\common_tests\
rem No game, no network, no file. Smart App Control can refuse a fresh test build: run it again.
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
if not exist ..\..\build\common_tests mkdir ..\..\build\common_tests
cl /nologo /utf-8 /std:c++20 /EHa /O2 /W4 /external:I ..\..\colormod\third_party /external:W0 /Fo..\..\build\common_tests\ /Fe..\..\build\common_tests\net_guard_test.exe net_guard_test.cpp
if errorlevel 1 exit /b 1
..\..\build\common_tests\net_guard_test.exe
exit /b %errorlevel%
