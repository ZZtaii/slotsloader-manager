# Package an already built Linux-enabled Manager: the released build (a plain build.ps1, no -Checks) of the tested
# source. Never reads installed Data.
# Downloads and publishing are deliberately outside this packaging command.
param(
    [Parameter(Mandatory = $true)][string]$BuildDirectory,
    [Parameter(Mandatory = $true)][string]$LoaderZip,
    [Parameter(Mandatory = $true)][string]$SevenZipZip,
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$Python = 'python',
    [Parameter(Mandatory = $true)][string]$BetaLabel
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
if ($BetaLabel -notmatch '^[a-zA-Z0-9.-]+$') { throw 'BetaLabel must contain only letters, numbers, dots or hyphens.' }
if ((Test-Path -LiteralPath $OutputDirectory) -and (Get-ChildItem -LiteralPath $OutputDirectory -Force | Select-Object -First 1)) { throw 'Choose a new or empty output directory.' }
foreach ($name in @('Slotsloader Manager.exe', 'Slotsloader Manager.exe.config')) {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDirectory $name) -PathType Leaf)) { throw "Missing build file: $name" }
}
# 1.0.19: the bundled loader is the approved slots_loader entry of the repository's dependencies.json (the file
# build.ps1 embeds and tools\Package-Release.ps1 reads), published on the SF6 Mod Suite releases.
$listFile = Join-Path (Split-Path -Parent $project) 'dependencies.json'
if (-not (Test-Path -LiteralPath $listFile -PathType Leaf)) { throw "dependencies.json is missing: $listFile" }
$listText = [IO.File]::ReadAllText($listFile)
$list = $listText | ConvertFrom-Json
$entry = $list.packages.slots_loader
if ($list.format -ne 1 -or $list.source -ne 'Wael3rd/SF6-ModSuite' -or -not $entry) { throw 'dependencies.json: expected format 1, source Wael3rd/SF6-ModSuite and a slots_loader entry.' }
if (-not $entry.version -or [string]$entry.release -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,99}$' -or [string]$entry.file -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,199}\.zip$' -or [string]$entry.sha256 -notmatch '^[0-9a-fA-F]{64}$' -or -not ([long]$entry.size -gt 0)) { throw 'dependencies.json: the slots_loader entry is malformed.' }
$pin = [ordered]@{ name = $(if ($entry.name) { [string]$entry.name } else { 'SF6 Slots Loader' }); version = [string]$entry.version; release = [string]$entry.release; asset = [string]$entry.file; size = [long]$entry.size; sha256 = ([string]$entry.sha256).ToUpperInvariant(); host = [string]$list.source; suiteRelease = [string]$entry.release; slim = $false }
# 1.0.21 (as tools\Package-Release.ps1): when the list has slots_loader.slim, the Manager's slim zip (the same loader
# without the files the game doesn't need, made by the sync Action from the full zip) is the one bundled: the app's
# bundled-copy lookup (LoaderRelease) asks for that file name.
$slim = $entry.slim
if ($slim) {
    if ([string]$slim.repository -ne 'ZZtaii/slotsloader-manager' -or [string]$slim.release -notmatch '^slotsloader-v[A-Za-z0-9._+-]{1,90}$' -or [string]$slim.file -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,199}\.zip$' -or [string]$slim.sha256 -notmatch '^[0-9a-fA-F]{64}$' -or -not ([long]$slim.size -gt 0) -or ([string]$slim.from_sha256).ToUpperInvariant() -ne $pin.sha256) { throw 'dependencies.json: slots_loader.slim is malformed or made from another zip.' }
    $pin.release = [string]$slim.release; $pin.asset = [string]$slim.file; $pin.size = [long]$slim.size; $pin.sha256 = ([string]$slim.sha256).ToUpperInvariant(); $pin.host = [string]$slim.repository; $pin.slim = $true
}
if ((Get-Item -LiteralPath $LoaderZip).Length -ne $pin.size -or (Get-FileHash -LiteralPath $LoaderZip -Algorithm SHA256).Hash -ne $pin.sha256) { throw "Loader archive does not match the approved slots_loader entry of dependencies.json ($($pin.asset), $($pin.size) bytes, SHA-256 $($pin.sha256))." }
# The built Manager must embed this same list, or its bundled-copy lookup would not accept the zip.
$exeBytes = [IO.File]::ReadAllBytes((Join-Path $BuildDirectory 'Slotsloader Manager.exe'))
$assembly = [Reflection.Assembly]::ReflectionOnlyLoad($exeBytes)
# 1.0.28: only the released build (a plain build.ps1) is packaged; the -Checks build that test.ps1 runs holds the checks.
foreach ($checkType in @('SlotsInstaller.IntegrationTests', 'SlotsInstaller.LinuxPlatformChecks', 'SlotsInstaller.LinuxVisualChecks')) {
    if ($assembly.GetType($checkType, $false) -ne $null) { throw "The build holds check code ($checkType): package a plain build.ps1, never -Checks." }
}
$embedded = $assembly.GetManifestResourceStream('SlotsInstaller.Dependencies.json')
if ($embedded -eq $null) { throw 'The build has no embedded dependencies.json.' }
$reader = New-Object IO.StreamReader($embedded); $embeddedText = $reader.ReadToEnd(); $reader.Dispose()
if ($embeddedText.Replace("`r`n", "`n").Trim() -ne $listText.Replace("`r`n", "`n").Trim()) { throw 'The build embeds another dependencies.json than the repository has: rebuild and retest.' }
# This exact source pin is used by Manager's own verified download path.
$sevenSource = Get-Content -LiteralPath (Join-Path $project 'src\SevenZipTool.cs') -Raw
$sevenHash = [regex]::Match($sevenSource, 'Sha256 = "([A-Fa-f0-9]{64})"').Groups[1].Value
$sevenSize = [regex]::Match($sevenSource, 'Asset = "7-Zip-[^"]+", Size = (\d+)').Groups[1].Value
if (-not $sevenHash -or -not $sevenSize -or (Get-Item -LiteralPath $SevenZipZip).Length -ne [long]$sevenSize -or (Get-FileHash -LiteralPath $SevenZipZip -Algorithm SHA256).Hash -ne $sevenHash) { throw '7-Zip archive does not match the source release pin.' }
# 1.1: the version as written (AssemblyInformationalVersion), so 1.1 stays 1.1: "SlotsLoader-Manager-1.1-linux".
$version = [string](Get-Item -LiteralPath (Join-Path $BuildDirectory 'Slotsloader Manager.exe')).VersionInfo.ProductVersion
if ($version -notmatch '^\d+\.\d+(\.\d+)?$') { throw "The exe's product version '$version' is not a plain version." }
foreach ($name in @('Inter-Regular.ttf', 'Inter-Bold.ttf', 'Inter-Italic.ttf', 'Inter-BoldItalic.ttf', 'OFL-Inter.txt', 'LiberationMono-Regular.ttf', 'LiberationMono-Bold.ttf', 'LiberationMono-Italic.ttf', 'LiberationMono-BoldItalic.ttf', 'OFL-Liberation.txt')) {
    $font = Join-Path (Join-Path $BuildDirectory 'Fonts') $name
    $sourceFont = Join-Path (Join-Path $project 'assets\fonts') $name
    if (-not (Test-Path -LiteralPath $font -PathType Leaf) -or (Get-FileHash -LiteralPath $font -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $sourceFont -Algorithm SHA256).Hash) { throw "Missing or unverified Linux font: $name" }
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
$stage = Join-Path $output "SlotsLoader-Manager-$version-$BetaLabel"
$app = Join-Path $stage 'app'
$linux = Join-Path $stage 'linux'
New-Item -ItemType Directory -Path $app, $linux, (Join-Path $app 'Slotsloader'), (Join-Path $app '7-Zip') -Force | Out-Null
foreach ($name in @('Slotsloader Manager.exe', 'Slotsloader Manager.exe.config')) { Copy-Item -LiteralPath (Join-Path $BuildDirectory $name) -Destination $app }
$packagedFonts = Join-Path $app 'Fonts'
New-Item -ItemType Directory -Path $packagedFonts -Force | Out-Null
foreach ($name in @('Inter-Regular.ttf', 'Inter-Bold.ttf', 'Inter-Italic.ttf', 'Inter-BoldItalic.ttf', 'OFL-Inter.txt', 'LiberationMono-Regular.ttf', 'LiberationMono-Bold.ttf', 'LiberationMono-Italic.ttf', 'LiberationMono-BoldItalic.ttf', 'OFL-Liberation.txt')) {
    Copy-Item -LiteralPath (Join-Path (Join-Path $BuildDirectory 'Fonts') $name) -Destination $packagedFonts
}
Copy-Item -LiteralPath $LoaderZip -Destination (Join-Path (Join-Path $app 'Slotsloader') $pin.asset)
foreach ($name in @('launcher.py', 'host.py', 'updater.py', 'bottle.yml')) { Copy-Item -LiteralPath (Join-Path (Join-Path $project 'linux') $name) -Destination $linux }
Copy-Item -LiteralPath (Join-Path $project 'assets\slotsloader.ico') -Destination $linux
foreach ($name in @('install.sh', 'Install SlotsLoader Manager.desktop', 'README.md')) { Copy-Item -LiteralPath (Join-Path (Join-Path $project 'linux') $name) -Destination $stage }
Copy-Item -LiteralPath (Join-Path $project 'LICENSE') -Destination (Join-Path $stage 'LICENSE')
Copy-Item -LiteralPath (Join-Path $project 'THIRD_PARTY_NOTICES.md') -Destination $stage
$utf8 = New-Object Text.UTF8Encoding($false)
$notices = @'
SlotsLoader Manager Linux compatibility package

Inter 4.1: unmodified Regular, Bold, Italic and Bold Italic fonts by the Inter
Project Authors, under the SIL Open Font License 1.1. See app/Fonts/OFL-Inter.txt.
Official source and release: https://github.com/rsms/inter/releases/tag/v4.1

Liberation Mono 2.1.5: unmodified Regular, Bold, Italic and Bold Italic fonts,
copyright Google Corporation and Red Hat, Inc., under the SIL Open Font License
1.1. See app/Fonts/OFL-Liberation.txt and the official source release:
https://github.com/liberationfonts/liberation-fonts/releases/tag/2.1.5

Manager, including its Linux launcher and helper: see LICENSE (personal-use
source-available terms) and THIRD_PARTY_NOTICES.md (embedded component notices).

7-Zip: unmodified official x64 binary distribution, pinned by SHA-256 in the source.
The bundled 7-Zip/License.txt contains the applicable LGPL and unRAR restrictions.
7-Zip source and notices: https://www.7-zip.org/

SF6 Slots Loader: by Wael3rd, from the SF6 Mod Suite releases
(https://github.com/Wael3rd/SF6-ModSuite/releases), under the MIT License. The
release archive approved in this repository's dependencies.json is included
under app/Slotsloader, checked by size and SHA-256: either unmodified, or the
Manager's slim copy of it (the same files, without the ones the game does not
need, as listed in dependencies.json). Its license and third-party notices are
appended below.

Bottles, Wine, Microsoft .NET Framework and Microsoft GDI+ are NOT redistributed
in this package. GDI+ is downloaded by Bottles under Microsoft's EULA and copied
privately into the installed app after verification; it is never in this archive.
Bottles downloads its runner and dependencies during graphical setup under their
own licences. This package invokes Bottles through its documented public CLI.
Bottles: https://usebottles.com/  Wine: https://www.winehq.org/

Linux launcher and host helper are supplied as readable Python source alongside
the application. See the repository licence.
'@
$noticePath = Join-Path $stage 'THIRD_PARTY_NOTICES.md'
$loaderLine = "$($pin.name) $($pin.version), SF6 Mod Suite release $($pin.suiteRelease)" + $(if ($pin.slim) { " (slim copy: $($pin.host) release $($pin.release))" } else { "" }) + ", app/Slotsloader/$($pin.asset), $($pin.size) bytes, SHA-256 $($pin.sha256)."
$combined = [IO.File]::ReadAllText($noticePath) + "`n`n## Linux package components`n`n" + $notices + "`n`n## Bundled SF6 Slots Loader license`n`n" + $loaderLine + "`n`n" + [IO.File]::ReadAllText((Join-Path (Split-Path -Parent $project) 'LICENSE')) + "`n`n## Bundled SF6 Slots Loader third-party notices`n`n" + [IO.File]::ReadAllText((Join-Path (Split-Path -Parent $project) 'THIRD_PARTY.md'))
[IO.File]::WriteAllText($noticePath, $combined.Replace("`r`n", "`n") + "`n", $utf8)
$script = @'
import hashlib,json,pathlib,sys,zipfile
stage=pathlib.Path(sys.argv[1]); seven=pathlib.Path(sys.argv[2]); version=sys.argv[3]
required={'7z.exe','7z.dll','License.txt'}
with zipfile.ZipFile(seven) as z:
    entries={}
    for member in z.infolist():
        if member.is_dir(): continue
        parts=pathlib.PurePosixPath(member.filename.replace('\\','/')).parts
        if '..' in parts or member.filename.startswith('/'):
            raise SystemExit('Unsafe 7-Zip archive member')
        if parts[-1] in required:
            if parts[-1] in entries: raise SystemExit('Duplicate 7-Zip archive member')
            entries[parts[-1]]=member
    if set(entries)!=required: raise SystemExit('7-Zip release is incomplete')
    for name,member in entries.items(): (stage/'app'/'7-Zip'/name).write_bytes(z.read(member))
files={}
for p in sorted(stage.rglob('*')):
    if not p.is_file(): continue
    name=p.relative_to(stage).as_posix()
    if p.name.casefold()=='gdiplus.dll': raise SystemExit('Microsoft GDI+ must be downloaded by Bottles, never packaged')
    if any(part.casefold()=='data' for part in p.relative_to(stage).parts): raise SystemExit('User Data must never be packaged')
    if not name.startswith('app/') and p.suffix in ('.py','.sh','.desktop','.yml','.md','.txt'):
        p.write_bytes(p.read_bytes().replace(b'\r\n',b'\n'))
    files[name]=hashlib.sha256(p.read_bytes()).hexdigest()
(stage/'package.json').write_text(json.dumps({'format':1,'version':version,'files':files},indent=2)+'\n',encoding='utf-8')
archive=stage.parent/(stage.name+'.zip')
with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for p in sorted(stage.rglob('*')):
        if not p.is_file(): continue
        if p.is_symlink(): raise SystemExit('Archive must not contain links')
        name=stage.name+'/'+p.relative_to(stage).as_posix()
        if p.name in ('VALIDATION.md','VALIDATION.txt','CLI.md','Slotsloader CLI.exe','Slotsloader CLI.exe.config','package-linux.py'):
            raise SystemExit('Development files must not be shipped')
        info=zipfile.ZipInfo(name,date_time=(2026,1,1,0,0,0)); info.create_system=3
        info.external_attr=(0o100755 if name.endswith(('.sh','.desktop')) else 0o100644)<<16
        info.compress_type=zipfile.ZIP_DEFLATED
        z.writestr(info,p.read_bytes())
with zipfile.ZipFile(archive) as z:
    if z.testzip(): raise SystemExit('Archive verification failed')
    for m in z.infolist():
        if m.filename.endswith(('.sh','.desktop')) and not (m.external_attr>>16)&0o111: raise SystemExit('Launcher executable bit missing')
digest=hashlib.sha256(archive.read_bytes()).hexdigest()
(archive.parent/'SHA256SUMS.txt').write_text(digest+'  '+archive.name+'\n',encoding='utf-8')
print(str(archive)); print('SHA-256 '+digest)
'@
$helper = Join-Path $output 'package-linux.py'
[IO.File]::WriteAllText($helper, $script.Replace("`r`n", "`n"), $utf8)
& $Python $helper $stage $SevenZipZip "$version-$BetaLabel"
if ($LASTEXITCODE -ne 0) { throw 'Linux packaging or archive verification failed.' }
Write-Output 'Package created locally. No release was published and no installed Data was read.'
