@echo off
rem tools\sign\build.bat -- builds build\sf6sign.exe: the release manifest's signature (keygen, sign, verify; tools\sign\sf6sign.cpp).
rem Not shipped. The same signature code as the updater and the Manager: updater\src\update_sign.cpp, Monocypher (C, its own objects).
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
where cl >nul 2>&1 || call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0..\.."
set O=build\obj\sign
if not exist %O% mkdir %O%
set MC=common\third_party\monocypher
cl /nologo /c /O2 /MT /W3 /TC %MC%\monocypher.c %MC%\monocypher-ed25519.c /Fo%O%\
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS /Fo%O%\ tools\sign\sf6sign.cpp updater\src\update_sign.cpp %O%\monocypher.obj %O%\monocypher-ed25519.obj /Fe:build\sf6sign.exe /link /nologo bcrypt.lib advapi32.lib
if errorlevel 1 exit /b 1
echo OK: build\sf6sign.exe
exit /b 0
