@echo off
rem Builds and runs crash_report_net_test.exe (tools\sorter\crash_report.cpp against a stub server on 127.0.0.1) into build\sorter_tests\: no game, nothing leaves this PC.
rem Smart App Control can refuse a fresh test build: run it again.
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0\.."
if not exist ..\..\build\sorter_tests mkdir ..\..\build\sorter_tests
cl /nologo /utf-8 /std:c++20 /EHa /O2 /MT /W3 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /external:I ..\..\colormod\third_party /external:W0 /I ..\..\common /I ..\..\common\third_party /Fo..\..\build\sorter_tests\ /Fe..\..\build\sorter_tests\crash_report_net_test.exe tests\crash_report_net_test.cpp crash_report.cpp ..\..\updater\src\update_pe.cpp ..\..\updater\src\update_fs.cpp ..\..\updater\src\update_logic.cpp ..\..\common\third_party\miniz.c /link /nologo ws2_32.lib winhttp.lib bcrypt.lib dxgi.lib shell32.lib version.lib advapi32.lib ole32.lib user32.lib
if errorlevel 1 exit /b 1
cd /d "%~dp0\..\..\..\build\sorter_tests"
.\crash_report_net_test.exe
exit /b %errorlevel%
