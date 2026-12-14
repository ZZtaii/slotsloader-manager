@echo off
rem Builds and runs costume_show_test.exe (tools\sorter\costume_show.cpp: costume_slots.ini's show= lines, the mod each section
rem belongs to, the file's read and write in %TEMP%) into build\sorter_tests\: no game, nothing leaves this PC.
rem Smart App Control can refuse a fresh test build: run it again.
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
where cl >nul 2>&1 || call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0\.."
if not exist ..\..\build\sorter_tests mkdir ..\..\build\sorter_tests
cl /nologo /utf-8 /std:c++17 /EHsc /O2 /MT /W4 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /Fo..\..\build\sorter_tests\ /Fe..\..\build\sorter_tests\costume_show_test.exe tests\costume_show_test.cpp costume_show.cpp /link /nologo
if errorlevel 1 exit /b 1
cd /d "%~dp0\..\..\..\build\sorter_tests"
.\costume_show_test.exe
exit /b %errorlevel%
