# 1.0.28: a plain build is the released one: the app and the CLI without the checks. -Checks adds the check sources
# ($checkSources below) and defines CHECKS, which also turns on the check arguments (Program.cs) and the screenshot
# mode (MainForm.ConfigureScreenshot); test.ps1 builds that way. A released exe never holds check code.
param([string]$OutputDirectory = '', [switch]$Checks, [switch]$Assistant)
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSCommandPath
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $taskRoot 'out\build' }
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
# Linux uses the same app-local font in GDI and GDI+; Windows retains Segoe UI.
$fontOutput = Join-Path $OutputDirectory 'Fonts'
New-Item -ItemType Directory -Path $fontOutput -Force | Out-Null
foreach ($name in @('Inter-Regular.ttf', 'Inter-Bold.ttf', 'Inter-Italic.ttf', 'Inter-BoldItalic.ttf', 'OFL-Inter.txt', 'LiberationMono-Regular.ttf', 'LiberationMono-Bold.ttf', 'LiberationMono-Italic.ttf', 'LiberationMono-BoldItalic.ttf', 'OFL-Liberation.txt')) {
    Copy-Item -LiteralPath (Join-Path (Join-Path $taskRoot 'assets\fonts') $name) -Destination $fontOutput -Force
}
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$target = Join-Path $OutputDirectory 'Slotsloader Manager.exe'
$appIcon = Join-Path $taskRoot 'assets\slotsloader.ico'
# 1.0.19: the approved Slots Loader the app installs and offers: the repository's dependencies.json (one source of truth;
# the update check reads the same file online). Checked here, so a build never embeds a list the app would refuse.
$loaderPin = Join-Path (Split-Path -Parent $taskRoot) 'dependencies.json'
if (-not (Test-Path -LiteralPath $loaderPin)) { throw "dependencies.json is missing beside the manager folder: $loaderPin" }
$approved = [IO.File]::ReadAllText($loaderPin) | ConvertFrom-Json
$entry = $approved.packages.slots_loader
if ($approved.format -ne 1 -or $approved.source -ne 'Wael3rd/SF6-ModSuite' -or -not $entry -or -not $entry.version -or [string]$entry.release -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,99}$' -or [string]$entry.file -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,199}\.zip$' -or [string]$entry.sha256 -notmatch '^[0-9a-fA-F]{64}$' -or -not ([long]$entry.size -gt 0)) {
    throw "dependencies.json: the slots_loader entry is missing or malformed (format 1, source Wael3rd/SF6-ModSuite, version, release, file, size, sha256)." }
# 1.0.11: the BrewedVFX logo on the Settings → About credit card.
$brewedLogo = Join-Path $taskRoot 'assets\brewedvfx.png'
# 1.0.11: the in-app Help (gear → Help, F1), read by HelpDocument.cs.
$help = Join-Path $taskRoot 'docs\HELP.md'
# 7 Dec 2026: per master shader, game material files for the outdated-material repair (MaterialUpdate.cs).
$materialRefs = Join-Path $taskRoot 'assets\material-references.txt'
if (-not (Test-Path -LiteralPath $materialRefs)) { throw "assets\material-references.txt is missing: $materialRefs" }
# 30 Dec 2026: the codebooks of Wwise Vorbis songs (WwiseAudio.cs; THIRD_PARTY_NOTICES.md). The app only.
$codebooks = Join-Path $taskRoot 'assets\wwise-codebooks.bin.gz'
if (-not (Test-Path -LiteralPath $codebooks)) { throw "assets\wwise-codebooks.bin.gz is missing: $codebooks" }
# 1.3: the interface languages (src\Lang.cs). lang\<code>.txt also holds the translators' notes; only the en:/tr: pairs
# that have a translation go in, gzipped, as SlotsInstaller.Lang.<code>.txt.gz, and the translated Help lang\HELP.<code>.md
# as SlotsInstaller.Help.<code>.md.gz. Inside the exe, because the updater accepts no new files in a release zip.
# The app only: the command line stays English.
function Write-Gzip([string]$Text, [string]$Path) {
    $bytes = (New-Object Text.UTF8Encoding($false)).GetBytes($Text)
    $file = [IO.File]::Create($Path)
    try { $zip = New-Object IO.Compression.GZipStream($file, [IO.Compression.CompressionLevel]::Optimal); $zip.Write($bytes, 0, $bytes.Length); $zip.Dispose() } finally { $file.Dispose() }
}
$langDir = Join-Path $taskRoot 'lang'
$langObj = Join-Path $taskRoot 'obj\lang'
New-Item -ItemType Directory -Path $langObj -Force | Out-Null
$langResources = @()
# lang\languages.txt names them (code, name, English name, credits; tools/lang/catalogue.py import adds a line) and goes
# in too, so the Language menu lists exactly what was built.
$languageList = Join-Path $langDir 'languages.txt'
$languageCodes = @()
if (Test-Path -LiteralPath $languageList) {
    foreach ($line in [IO.File]::ReadAllLines($languageList, [Text.Encoding]::UTF8)) {
        if ($line.Trim().Length -eq 0 -or $line.StartsWith('#')) { continue }
        $code = $line.Split("`t")[0].Trim()
        if ($code -notmatch '^[a-z]{2,3}(-[A-Za-z0-9]{2,8})*$') { throw "lang\languages.txt: '$code' is not a language code" }
        $languageCodes += $code
    }
    $langResources += "/resource:$languageList,SlotsInstaller.Lang.languages.txt"
}
foreach ($code in $languageCodes) {
    $catalogue = Join-Path $langDir "$code.txt"
    if (-not (Test-Path -LiteralPath $catalogue)) { continue }
    $kept = New-Object Text.StringBuilder
    $en = $null
    foreach ($line in [IO.File]::ReadAllLines($catalogue, [Text.Encoding]::UTF8)) {
        if ($line.StartsWith('# Obsolete')) { break }   # text the source no longer has: kept for the translators only
        if ($line.StartsWith('en: ')) { $en = $line }
        elseif ($null -ne $en -and $line.StartsWith('tr:')) { if ($line.Length -gt 4) { [void]$kept.Append($en).Append("`n").Append($line).Append("`n") }; $en = $null }
    }
    $packed = Join-Path $langObj "$code.txt.gz"
    Write-Gzip $kept.ToString() $packed
    $langResources += "/resource:$packed,SlotsInstaller.Lang.$code.txt.gz"
    $helpText = Join-Path $langDir "HELP.$code.md"
    if (Test-Path -LiteralPath $helpText) {
        $packedHelp = Join-Path $langObj "HELP.$code.md.gz"
        Write-Gzip ([IO.File]::ReadAllText($helpText, [Text.Encoding]::UTF8)) $packedHelp
        $langResources += "/resource:$packedHelp,SlotsInstaller.Help.$code.md.gz"
    }
}
# Check builds: every English text as the pseudo-language (SLOTSLOADER_LANG=qps), so a screenshot shows what is not
# translated (plain English) and what may not fit (the pseudo text runs a third longer).
if ($Checks -and (Test-Path -LiteralPath (Join-Path $langDir 'ja.txt'))) {
    $all = New-Object Text.StringBuilder
    foreach ($line in [IO.File]::ReadAllLines((Join-Path $langDir 'ja.txt'), [Text.Encoding]::UTF8)) { if ($line.StartsWith('en: ')) { [void]$all.Append($line).Append("`ntr:`n") } }
    $packed = Join-Path $langObj 'qps.txt.gz'
    Write-Gzip $all.ToString() $packed
    $langResources += "/resource:$packed,SlotsInstaller.Lang.qps.txt.gz"
}
# 1.8 (the user): the Assistant and its knowledge pack are left out of every build but build.ps1 -Assistant.
$knowledge = @(); $assistantResource = @()
if ($Assistant) {
    # 2.4.0: the Assistant's knowledge pack, generated from the user-facing docs (deterministic; fails on excluded text).
    $knowledge = @(Join-Path $taskRoot 'obj\assistant-knowledge.md')
    & (Join-Path $taskRoot 'tools\Build-AssistantKnowledge.ps1') -Project $taskRoot -Output $knowledge[0]
    if (-not $?) { throw 'Assistant knowledge pack failed.' }
    $assistantResource = @("/resource:$($knowledge[0]),SlotsInstaller.AssistantKnowledge.md")
}
# 2.4.3: no personal or local paths in shipping source, docs or the knowledge pack.
& (Join-Path $taskRoot 'tools\Check-PublicPaths.ps1') -Project $taskRoot -Extra $knowledge
# 2.5.1: no other product named in the user docs or the knowledge pack.
& (Join-Path $taskRoot 'tools\Check-Wording.ps1') -Project $taskRoot -Extra $knowledge
# The pictures of Settings > Slotsloader (MainFormLoaderTab.cs): assets\loader-previews\<option id>.jpg (or .png), each
# embedded as SlotsInstaller.LoaderPreview.<option id>.jpg. The app draws a placeholder for an option without one.
$previewDir = Join-Path $taskRoot 'assets\loader-previews'
$previews = @(if (Test-Path -LiteralPath $previewDir) { Get-ChildItem -LiteralPath $previewDir -File | Where-Object { $_.Extension -in '.jpg', '.png' } | Sort-Object Name | ForEach-Object { "/resource:$($_.FullName),SlotsInstaller.LoaderPreview.$($_.Name.ToLowerInvariant())" } })
# The check sources: every src\*Checks.cs and the helpers only they use. A new check file ends in Checks.cs; a new
# helper of the checks is added here. A plain build fails when released code needs one of them.
$checkSources = @('IntegrationTests.cs', 'AssistantLiveCheck.cs', 'AssistantFixtures.cs', 'AssistantDemo.cs', 'AssistantMockServer.cs', 'LocalTestConfig.cs', 'UiAudit.cs', 'TestTier.cs', 'CheckRecycleBin.cs')
$sources = @(Get-ChildItem -LiteralPath (Join-Path $taskRoot 'src') -Filter '*.cs' | Sort-Object Name)
if ($Assistant) { $sources += @(Get-ChildItem -LiteralPath (Join-Path $taskRoot 'src\assistant') -Filter '*.cs' | Sort-Object Name) }
if (-not $Checks) { $sources = @($sources | Where-Object { $_.Name -notlike '*Checks.cs' -and $checkSources -notcontains $_.Name }) }
$sourceFiles = @($previews) + @($sources | ForEach-Object { $_.FullName })
$define = if ($Checks) { 'CHECKS' } else { 'RELEASED' }   # RELEASED is not read by any source; it keeps the two command lines the same shape
if ($Assistant) { $define += ';ASSISTANT' }
& $compiler /nologo /target:winexe "/define:$define" /main:SlotsInstaller.Program /platform:x64 /highentropyva+ /optimize+ "/out:$target" "/win32manifest:$(Join-Path $taskRoot 'src\app.manifest')" "/win32icon:$appIcon" "/resource:$appIcon,SlotsInstaller.AppIcon" $assistantResource "/resource:$loaderPin,SlotsInstaller.Dependencies.json" "/resource:$brewedLogo,SlotsInstaller.BrewedVfx.png" "/resource:$help,SlotsInstaller.Help.md" "/resource:$materialRefs,SlotsInstaller.MaterialReferences.txt" "/resource:$codebooks,SlotsInstaller.WwiseCodebooks.bin.gz" $langResources /r:Accessibility.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Web.Extensions.dll /r:System.Net.Http.dll /r:System.Security.dll /r:Microsoft.VisualBasic.dll $sourceFiles
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
Copy-Item -LiteralPath (Join-Path $taskRoot 'src\app.config') -Destination ($target + '.config') -Force
Write-Output "Built $target"
$cliTarget = Join-Path $OutputDirectory 'Slotsloader CLI.exe'
& $compiler /nologo /target:exe "/define:CLI;$define" /main:SlotsInstaller.CommandLineProgram /platform:x64 /highentropyva+ /optimize+ "/out:$cliTarget" "/win32manifest:$(Join-Path $taskRoot 'src\app.manifest')" "/win32icon:$appIcon" "/resource:$appIcon,SlotsInstaller.AppIcon" $assistantResource "/resource:$loaderPin,SlotsInstaller.Dependencies.json" "/resource:$brewedLogo,SlotsInstaller.BrewedVfx.png" "/resource:$help,SlotsInstaller.Help.md" "/resource:$materialRefs,SlotsInstaller.MaterialReferences.txt" /r:Accessibility.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Web.Extensions.dll /r:System.Net.Http.dll /r:System.Security.dll /r:Microsoft.VisualBasic.dll $sourceFiles
if ($LASTEXITCODE -ne 0) { throw 'CLI compilation failed.' }
Copy-Item -LiteralPath (Join-Path $taskRoot 'src\app.config') -Destination ($cliTarget + '.config') -Force
Write-Output "Built $cliTarget"
if ($Checks) { Write-Output 'This is the checks build (-Checks): for test.ps1, never for a release.' }
else {
    # A released exe holds none of the checks' code: these names exist only in the check sources and the screenshot mode.
    $latin = [Text.Encoding]::GetEncoding(28591)
    foreach ($built in @($target, $cliTarget)) {
        $image = $latin.GetString([IO.File]::ReadAllBytes($built))
        $found = @(@('IntegrationTests', 'CheckRecycleBin', 'LocalTestConfig', 'MockAnthropicServer', 'TcpListener', 'PrintWindow') | Where-Object { $image.Contains($_) })
        $found += @(@('powershell', 'EncodedCommand', 'mklink') | Where-Object { $image.Contains($latin.GetString([Text.Encoding]::Unicode.GetBytes($_))) })
        if ($found.Count) { throw "$(Split-Path -Leaf $built) holds check code ($($found -join ', ')): keep it in a src\*Checks.cs file or under #if CHECKS." }
    }
}
