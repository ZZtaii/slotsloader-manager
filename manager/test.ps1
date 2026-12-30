# A plain run is the lean set: core paths and data safety, no review PNGs (a few minutes). -Full adds every check's
# full-only cases and its PNGs; the release gate is -Full -RealArchives. -Only runs just the named checks (any of those below,
# real ones included), lean unless -Full is given too.
# Real-archive checks read your folders from -LocalConfig (default tests.local.json beside this script; untracked,
# see tests.local.example.json): GameRoot, Libraries, FluffyRoots, Archives.juri and so on. Nothing personal is in the source.
param([string]$OutputDirectory = '', [switch]$RealArchives, [switch]$Full, [switch]$Assistant, [string[]]$Only, [string]$LocalConfig = '')
$ErrorActionPreference = 'Stop'
$testProject = Split-Path -Parent $PSCommandPath
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $testProject ('out\tests-' + (Get-Date -Format 'yyyyMMdd-HHmmss')) }
# The self-test writes only inside the folder that holds this run's new output directory.
$testWorkspace = Split-Path -Parent ([IO.Path]::GetFullPath($OutputDirectory))
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new output directory for an isolated test run.' }
# 1.0.28: the checks are only in the -Checks build; the released exe (a plain build.ps1) holds none of them.
& (Join-Path $testProject 'build.ps1') -OutputDirectory $OutputDirectory -Checks -Assistant:$Assistant
$testExe = Join-Path $OutputDirectory 'Slotsloader Manager.exe'
$testFixtures = Join-Path $OutputDirectory 'fixtures'
if (-not $LocalConfig) { $LocalConfig = Join-Path $testProject 'tests.local.json' }
$env:SLOTSLOADER_TEST_CONFIG = $LocalConfig; $env:SLOTSLOADER_PROJECT = $testProject; $env:SLOTSLOADER_WORKSPACE = $testWorkspace; $env:SLOTSLOADER_NO_DETECT = '1'
$env:SLOTSLOADER_TEST_FULL = if ($Full) { '1' } else { '' }
$local = if (Test-Path -LiteralPath $LocalConfig) { Get-Content -LiteralPath $LocalConfig -Raw | ConvertFrom-Json } else { $null }
$realGame = if ($local) { $local.GameRoot } else { '<set GameRoot in tests.local.json>' }
$realJuri = if ($local -and $local.Archives.juri) { $local.Archives.juri } else { '<set Archives.juri in tests.local.json>' }
# 1.0.20: convert-real needs a real RAR outside the libraries once these hold none (Convert RAR to ZIP): Archives.convertRar, else viperHair.
$realRar = if ($local -and $local.Archives.convertRar) { $local.Archives.convertRar } elseif ($local -and $local.Archives.viperHair) { $local.Archives.viperHair } else { '<set Archives.convertRar in tests.local.json>' }
New-Item -ItemType Directory -Path (Join-Path $OutputDirectory 'Data') -Force | Out-Null
@{ GameRoot = (Join-Path $testFixtures 'game'); Libraries = @(); SevenZipPath = 'C:\Program Files\7-Zip\7z.exe' } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $OutputDirectory 'Data\settings.json') -Encoding UTF8
$testCases = @(
    @{ Name='linux'; Arguments=@('--linux-check', ('"' + (Join-Path $OutputDirectory 'linux-check') + '"')) },
    @{ Name='linux-ui'; Arguments=@('--linux-ui-check', ('"' + (Join-Path $OutputDirectory 'linux-ui-check') + '"')) },
    @{ Name='generated'; Arguments=@('--self-test-extra', ('"' + $testFixtures + '"')) },
    @{ Name='backend'; Arguments=@('--self-test', ('"' + $testFixtures + '"'), 'generated') },
    @{ Name='outfit-sets'; Arguments=@('--set-check', ('"' + $testFixtures + '"')) },
    @{ Name='outfit-set-ui'; Arguments=@('--set-ui-check', ('"' + $testFixtures + '"')) },
    @{ Name='layout'; Arguments=@('--layout-check') },
    @{ Name='fields'; Arguments=@('--field-check', ('"' + (Join-Path $OutputDirectory 'field-check') + '"')) },
    @{ Name='ui-polish'; Arguments=@('--polish-check', ('"' + $testFixtures + '"')) },
    @{ Name='replace'; Arguments=@('--replace-check', ('"' + $testFixtures + '"')) },
    @{ Name='replace-ui'; Arguments=@('--replace-ui-check', ('"' + $testFixtures + '"')) },
    @{ Name='filters'; Arguments=@('--filter-check', ('"' + (Join-Path $OutputDirectory 'filter-check') + '"')) },
    @{ Name='loader'; Arguments=@('--loader-check', ('"' + (Join-Path $OutputDirectory 'loader-check') + '"')) },
    @{ Name='updates'; Arguments=@('--updates-check', ('"' + (Join-Path $OutputDirectory 'updates-check') + '"')) },
    @{ Name='history'; Arguments=@('--history-check', ('"' + (Join-Path $OutputDirectory 'history-check') + '"')) },
    @{ Name='library-delete'; Arguments=@('--delete-check', ('"' + (Join-Path $OutputDirectory 'delete-check') + '"')) },
    @{ Name='convert'; Arguments=@('--convert-check', ('"' + (Join-Path $OutputDirectory 'convert-check') + '"')) },
    @{ Name='variants'; Arguments=@('--variants-check', ('"' + $testFixtures + '"')) },
    @{ Name='slots'; Arguments=@('--slots-check', ('"' + $testFixtures + '"')) },
    @{ Name='links'; Arguments=@('--links-check', ('"' + (Join-Path $OutputDirectory 'links-check') + '"')) },
    @{ Name='suite'; Arguments=@('--suite-check', ('"' + (Join-Path $OutputDirectory 'suite-check') + '"')) },
    @{ Name='queue'; Arguments=@('--queue-check', ('"' + (Join-Path $OutputDirectory 'queue-check') + '"')) },
    @{ Name='material'; Arguments=@('--material-check', ('"' + (Join-Path $OutputDirectory 'material-check') + '"')) },
    @{ Name='music'; Arguments=@('--music-check', ('"' + (Join-Path $OutputDirectory 'music-check') + '"')) },
    @{ Name='wording'; Arguments=@('--wording-check', ('"' + $testFixtures + '"')) },
    @{ Name='languages'; Arguments=@('--lang-check', ('"' + (Join-Path $OutputDirectory 'lang-check') + '"')) }
)
# 1.8: the Assistant is only in a -Assistant build, so its checks run only with it.
if ($Assistant) {
    $testCases += @{ Name='assistant'; Arguments=@('--assistant-check', ('"' + $testFixtures + '"')) }
    $testCases += @{ Name='assistant-ui'; Arguments=@('--assistant-ui-check', ('"' + $testFixtures + '"')) }
}
$realCases = @(
    @{Name='real-backend'; Arguments=@('--self-test', ('"' + $testFixtures + '"'))},
    @{Name='bundle-layout'; Arguments=@('--layout-check', ('"' + $realJuri + '"'))},
    @{Name='replace-real'; Arguments=@('--replace-real-check', ('"' + (Join-Path $OutputDirectory 'replace-real') + '"'))},
    @{Name='filter-real'; Arguments=@('--filter-real-check', ('"' + (Join-Path $OutputDirectory 'filter-real') + '"'), ('"' + $realGame + '"'))},
    @{Name='loader-real'; Arguments=@('--loader-real-check', ('"' + (Join-Path $OutputDirectory 'loader-real') + '"'))},
    @{Name='convert-real'; Arguments=@('--convert-real-check', ('"' + (Join-Path $OutputDirectory 'convert-real') + '"'), ('"' + $realRar + '"'))},
    @{Name='history-real'; Arguments=@('--history-real-check', ('"' + (Join-Path $OutputDirectory 'history-real') + '"'), ('"' + $realGame + '"'))},
    @{Name='music-real'; Arguments=@('--music-real-check', ('"' + (Join-Path $OutputDirectory 'music-real') + '"'))},
    @{Name='material-real'; Arguments=@('--material-real-check', ('"' + (Join-Path $OutputDirectory 'material-real') + '"'), ('"' + $realGame + '"'))}
)
if ($Only) {
    $allCases = $testCases + $realCases
    $wanted = @($Only | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
    $unknown = @($wanted | Where-Object { $allCases.Name -notcontains $_ })
    if ($unknown.Count) { throw ('Unknown check: ' + ($unknown -join ', ') + '. Known: ' + ($allCases.Name -join ', ')) }
    $testCases = @($allCases | Where-Object { $wanted -contains $_.Name })
} else {
    if ($RealArchives -and -not $local) { throw ('-RealArchives needs ' + $LocalConfig + ': copy tests.local.example.json and fill in your folders.') }
    if ($RealArchives) { $testCases += $realCases }
}
$runClock = [Diagnostics.Stopwatch]::StartNew()
foreach ($testCase in $testCases) {
    $caseClock = [Diagnostics.Stopwatch]::StartNew()
    $testProcess = Start-Process -FilePath $testExe -ArgumentList $testCase.Arguments -WindowStyle $(if ($testCase.Style) { $testCase.Style } else { 'Hidden' }) -Wait -PassThru -RedirectStandardOutput (Join-Path $OutputDirectory ($testCase.Name + '-stdout.txt')) -RedirectStandardError (Join-Path $OutputDirectory ($testCase.Name + '-stderr.txt'))
    Write-Output ($testCase.Name + ' exit: ' + $testProcess.ExitCode + ' (' + [Math]::Round($caseClock.Elapsed.TotalSeconds, 1) + ' s)')
    if ($testProcess.ExitCode -ne 0) { throw ('Check failed: ' + $testCase.Name + '. Read reports and Data/log.txt in ' + $OutputDirectory) }
}
Write-Output ('All requested checks passed (' + $(if ($Full) { 'full' } else { 'lean' }) + ', ' + [Math]::Round($runClock.Elapsed.TotalSeconds) + ' s). Reports and generated fixtures: ' + $OutputDirectory)
