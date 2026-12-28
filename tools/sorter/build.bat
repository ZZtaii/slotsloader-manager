@echo off
rem tools\sorter\build.bat -- builds build\SF6_OVERDRIVE_Manager.exe (SF6 OVERDRIVE MANAGER, the SF6 Mod Sorter before 2.0.0) (MSVC, C++17, static CRT, Windows subsystem; Direct2D + DirectWrite).
rem The suite's updater (updater\src, C++20) is compiled in with the flags of its own tests: the same code as in the game.
rem Its objects go in build\obj\sorter only: the loaders' sources it shares (common\, costumes\loader\, stages\loader\) are
rem compiled again there with the root build's flags, so building it never rebuilds or overwrites another binary of build\.
rem probe_costume.cpp and probe_stage.cpp include loader_core.cpp and stage_loader.cpp whole (see their header comments).
rem pak_build.cpp builds the paks with the game's own amd_ags_x64.dll (pak_build.hpp): the exe exports SF6SlotsLoader_BuildHost
rem (/NOIMPLIB /NOEXP: no .lib nor .exp for that).
rem Needs build\archive_deps.lib (the archive decoders, built by "build.bat archive_deps" when missing).
rem Also links build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe: the same objects, but the updater's signature check
rem (updater\src\update_sign.cpp) compiled with SF6UP_TEST_KEYS, so that it trusts the TEST keys only (updater\tests\test_keys.hpp),
rem never the release keys. For the offline tests (tools\sorter\tests\manager_install_test.py); never packaged, never shipped.
setlocal
set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
where cl >nul 2>&1 || call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0..\.."
set B=build
set O=build\obj\sorter
if not exist %O% mkdir %O%
if not exist %B%\archive_deps.lib (
    echo ERROR: build\archive_deps.lib is missing: run "build.bat archive_deps" first
    exit /b 1
)
set C=common
set CO=costumes\loader
set ST=stages\loader
set S=tools\sorter
rem The root build's flags (build.bat CF), so the loaders' code compiled here behaves as in the loader
set CF=/nologo /MP /bigobj /std:c++17 /O2 /MT /EHa /W3 /D_CRT_SECURE_NO_WARNINGS /I"%C%" /I"%C%\third_party" /I"%CO%" /I"%ST%" /I"proxy"

echo === SF6_OVERDRIVE_Manager.exe: the loaders' sources ===
cl %CF% /c /Fo%O%\ %C%\third_party\zstddeclib.c %C%\third_party\miniz.c %C%\pak.cpp %C%\vfx_colour_table.cpp %C%\archive.cpp %C%\fighter_names.cpp %CO%\patch.cpp %CO%\swap_repairs.cpp %CO%\structural_scene.cpp %CO%\structural_msg.cpp %CO%\vanilla_inventory.cpp %CO%\colour_follow.cpp %ST%\stage_log.cpp %ST%\stage_classify.cpp %ST%\preview_tex.cpp %ST%\music_wem.cpp %ST%\music_slots.cpp %ST%\title_audio.cpp %ST%\sound_mods.cpp %ST%\vfx_mods.cpp
if errorlevel 1 exit /b 1
echo === SF6_OVERDRIVE_Manager.exe: the sorter ===
cl %CF% /c /Fo%O%\ %S%\guide.cpp %S%\keylabel.cpp %S%\probe_costume.cpp %S%\probe_stage.cpp %S%\classify.cpp %S%\place.cpp %S%\gamedir.cpp %S%\pictures.cpp %S%\music.cpp %S%\crash_report.cpp %S%\this_pc.cpp %S%\update_push.cpp %S%\ui.cpp %S%\main.cpp %S%\pak_build.cpp %S%\mod_remove.cpp %S%\costume_show.cpp %S%\uninstall.cpp %S%\hitbox_colours.cpp
if errorlevel 1 exit /b 1
echo === SF6_OVERDRIVE_Manager.exe: the suite's updater ===
set U=updater\src
set MC=%C%\third_party\monocypher
cl /nologo /c /O2 /MT /W0 /TC %MC%\monocypher.c %MC%\monocypher-ed25519.c /Fo%O%\
if errorlevel 1 exit /b 1
set UF=/nologo /MP /std:c++20 /O2 /MT /EHa /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /DWIN32_LEAN_AND_MEAN /external:I colormod\third_party /external:W0
cl %UF% /c /Fo%O%\ %U%\update_logic.cpp %U%\update_fs.cpp %U%\update_install.cpp %U%\update_net.cpp %U%\update_sys.cpp %U%\update_text.cpp %U%\update_pe.cpp %U%\update_sign.cpp %S%\suite_update.cpp %S%\keep_pak.cpp %S%\guide_pics.cpp
if errorlevel 1 exit /b 1
if not exist %O%\testkeys mkdir %O%\testkeys
cl %UF% /DSF6UP_TEST_KEYS /c /Fo%O%\testkeys\ %U%\update_sign.cpp
if errorlevel 1 exit /b 1
echo === SF6_OVERDRIVE_Manager.exe: its icon and version info (res\manager.rc, the version of version.hpp) ===
for /f "tokens=6 delims==; " %%v in ('findstr /c:"kSorterVersion =" %S%\version.hpp') do set "SV=%%~v"
for /f "tokens=1-3 delims=." %%a in ("%SV%") do (set "SV1=%%a" & set "SV2=%%b" & set "SV3=%%c")
echo === SF6_OVERDRIVE_Manager.exe: the guide pack (guide\site -^> build\guide.pack: the 14 texts and the pictures' hashes, linked as a resource) ===
python -I %S%\guide_pack.py guide\site %B%\guide.pack
if errorlevel 1 exit /b 1
rc /nologo /i %B% /d VER_MAJ=%SV1% /d VER_MIN=%SV2% /d VER_PAT=%SV3% /d "VER_STR=\"%SV%\"" /fo %O%\manager.res %S%\res\manager.rc
if errorlevel 1 exit /b 1
set OBJS=%O%\manager.res %O%\guide.obj %O%\keylabel.obj %O%\main.obj %O%\pak_build.obj %O%\mod_remove.obj %O%\costume_show.obj %O%\uninstall.obj %O%\hitbox_colours.obj %O%\ui.obj %O%\classify.obj %O%\place.obj %O%\gamedir.obj %O%\pictures.obj %O%\music.obj %O%\crash_report.obj %O%\this_pc.obj %O%\update_push.obj %O%\probe_costume.obj %O%\probe_stage.obj ^
  %O%\zstddeclib.obj %O%\miniz.obj %O%\pak.obj %O%\vfx_colour_table.obj %O%\archive.obj %O%\fighter_names.obj %O%\patch.obj %O%\swap_repairs.obj ^
  %O%\structural_scene.obj %O%\structural_msg.obj %O%\vanilla_inventory.obj %O%\colour_follow.obj ^
  %O%\stage_log.obj %O%\stage_classify.obj %O%\preview_tex.obj %O%\music_wem.obj %O%\music_slots.obj %O%\title_audio.obj %O%\sound_mods.obj %O%\vfx_mods.obj ^
  %O%\suite_update.obj %O%\keep_pak.obj %O%\guide_pics.obj %O%\update_logic.obj %O%\update_fs.obj %O%\update_install.obj %O%\update_net.obj %O%\update_sys.obj ^
  %O%\update_text.obj %O%\update_pe.obj %O%\monocypher.obj %O%\monocypher-ed25519.obj
set LIBS=%B%\archive_deps.lib winhttp.lib bcrypt.lib advapi32.lib shell32.lib ole32.lib user32.lib gdi32.lib d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib version.lib dxgi.lib
link /nologo /INCREMENTAL:NO /MACHINE:X64 /SUBSYSTEM:WINDOWS /NOIMPLIB /NOEXP /OUT:%B%\SF6_OVERDRIVE_Manager.exe %OBJS% %O%\update_sign.obj %LIBS%
if errorlevel 1 exit /b 1
if not exist %B%\update_tests mkdir %B%\update_tests
link /nologo /INCREMENTAL:NO /MACHINE:X64 /SUBSYSTEM:WINDOWS /NOIMPLIB /NOEXP /OUT:%B%\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe %OBJS% %O%\testkeys\update_sign.obj %LIBS%
if errorlevel 1 exit /b 1
echo OK: build\SF6_OVERDRIVE_Manager.exe (and build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe, tests only)
exit /b 0
