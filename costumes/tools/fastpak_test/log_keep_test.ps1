# SF6_CostumeLoader.log is never lost by a later step of the build that wrote it, offline.
#
# The log is started again when it is over 1 MB, once, at the start of a build (log_rotate). Until 12/12 every opening of
# the log did it, the costume_slots.ini step after the build included: a build that took the log past 1 MB lost all of it
# there. Scenarios:
#   grows: a log just under 1 MB (a marker line, then filler); the build writes past 1 MB: the log must keep the marker
#          and the build's first line ("=== SF6 Costume Slot Loader ===")
#   big:   a log over 1 MB: started again at the build's start (no marker), the build's lines in it; the log it replaces is
#          kept whole as SF6_CostumeLoader.log.1 (13/12: never deleted)
# The lab's registry fingerprint is cleared first, so that each run builds.
#
#   powershell -File log_keep_test.ps1 -Exe <costume_loader.exe> -Lab <game folder copy> -BasePak <re_chunk_000.pak>
#
# Exit code 0 when both scenarios pass.
param(
    [Parameter(Mandatory)] [string]$Exe,
    [Parameter(Mandatory)] [string]$Lab,
    [Parameter(Mandatory)] [string]$BasePak
)
$ErrorActionPreference = "Stop"
$log = Join-Path $Lab "SF6_CostumeLoader.log"
$reg = Join-Path $Lab "reframework\data\SF6_Costumes_Data\registry.json"
$marker = "LOG_KEEP_TEST_MARKER"
$fail = 0

function Run-With([int]$bytes) {
    if (Test-Path $reg) {
        $t = [IO.File]::ReadAllText($reg) -replace '"fingerprint": "[^"]*"', '"fingerprint": ""'
        [IO.File]::WriteAllText($reg, $t)
    }
    $head = "$marker`r`n"
    $fill = New-Object string ('x', ($bytes - $head.Length))
    [IO.File]::WriteAllText($log, $head + $fill)
    & $Exe $Lab --base-pak $BasePak > $null
    $code = $LASTEXITCODE
    $exists = Test-Path $log
    $text = if ($exists) { [IO.File]::ReadAllText($log) } else { "" }
    [PSCustomObject]@{
        Code   = $code
        Size   = if ($exists) { (Get-Item $log).Length } else { 0 }
        Marker = $text.Contains($marker)
        Start  = $text.Contains("=== SF6 Costume Slot Loader ===")
    }
}

$g = Run-With (1024 * 1024 - 256)
$ok = $g.Code -eq 0 -and $g.Marker -and $g.Start -and $g.Size -gt 1024 * 1024
"grows: exit $($g.Code), $($g.Size) bytes, marker $($g.Marker), build's lines $($g.Start): $(if ($ok) { 'PASS' } else { 'FAIL' })"
if (-not $ok) { $fail++ }

$old = "$log.1"
Remove-Item $old -ErrorAction SilentlyContinue
$b = Run-With (1536 * 1024)
$kept = (Test-Path $old) -and (Get-Item $old).Length -eq 1536 * 1024 -and [IO.File]::ReadAllText($old).Contains($marker)
$ok = $b.Code -eq 0 -and -not $b.Marker -and $b.Start -and $kept
"big: exit $($b.Code), $($b.Size) bytes, marker $($b.Marker), build's lines $($b.Start), previous log kept as .1 $($kept): $(if ($ok) { 'PASS' } else { 'FAIL' })"
if (-not $ok) { $fail++ }

exit $(if ($fail) { 1 } else { 0 })
