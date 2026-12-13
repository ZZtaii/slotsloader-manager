# The build cache (bcache in loader_core.cpp) against a full build, one scenario at a time, offline.
#
# The lab's mods are already changed for the scenario (an archive added or removed, variant_choices.json, a file changed...).
# 1. -New builds from the lab's state (its build_cache.bin as the last build left it): the "cached" outputs.
# 2. The state of before step 1 is put back (the files beside the registry, costume_slots.ini), the pak and pak_sources.tsv
#    are deleted, build_cache.bin too: -Old makes a full build. The "full" outputs.
# 3. Compared: every entry of the pak (paktool digests: hash, size, FNV of the bytes), registry.json (pak_id masked: the pak's
#    size and date), costume_options.json / outfits.json / variants.json ("generated" masked), colour_owners.txt,
#    loose_probes.tsv, costume_slots.ini. build_cache.bin of step 1 is put back for the next scenario.
#
#   powershell -File build_cache_test.ps1 -Name <scenario> -Lab <lab game folder> -BasePak <game>\re_chunk_000.pak
#       -DlcDir <game>\dlc -New <costume_loader.exe with the cache> -Old <reference costume_loader.exe> -PakTool <paktool.exe>
#
# Only files under the lab are written or deleted; the results go to <lab>\..\bcache_test\<scenario>. Exit code 0 when the
# outputs are identical.
param(
    [Parameter(Mandatory)] [string]$Name,
    [Parameter(Mandatory)] [string]$Lab,
    [Parameter(Mandatory)] [string]$BasePak,
    [Parameter(Mandatory)] [string]$DlcDir,
    [Parameter(Mandatory)] [string]$New,
    [Parameter(Mandatory)] [string]$Old,
    [Parameter(Mandatory)] [string]$PakTool
)
$ErrorActionPreference = "Stop"
$data = Join-Path $Lab "reframework\data\SF6_Costumes_Data"
$ini = Join-Path $Lab "reframework\costume_mods\costume_slots.ini"
$out = Join-Path (Split-Path $Lab -Parent) "bcache_test\$Name"
foreach ($d in "pre", "cached", "full") { New-Item -ItemType Directory -Force (Join-Path $out $d) | Out-Null }
$env:SF6_COSTUME_LOADER_BASE_PAK = $BasePak
$env:SF6_COSTUME_TEST_DLC_DIR = $DlcDir
Get-ChildItem $data -File | Copy-Item -Destination (Join-Path $out "pre")
if (Test-Path $ini) { Copy-Item $ini (Join-Path $out "pre") }

function Get-Pak { Get-ChildItem $Lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1 }
function Invoke-Build([string]$exe, [string]$dir) {
    $log = Join-Path $Lab "SF6_CostumeLoader.log"
    if (Test-Path $log) { Remove-Item $log }
    $t = Measure-Command { & $exe $Lab | Out-Null }
    "rc=$LASTEXITCODE $([int]$t.TotalMilliseconds) ms" | Set-Content -Encoding utf8 (Join-Path $dir "build.txt")
    Copy-Item $log $dir
    foreach ($f in "colour_owners.txt", "loose_probes.tsv") { $p = Join-Path $data $f; if (Test-Path $p) { Copy-Item $p $dir } }
    if (Test-Path $ini) { Copy-Item $ini $dir }
    (Get-Content -Raw (Join-Path $data "registry.json")) -replace '"pak_id": "[^"]*"', '"pak_id": "-"' |
        Set-Content -NoNewline -Encoding utf8 (Join-Path $dir "registry.json")
    foreach ($j in "costume_options", "outfits", "variants") {
        (Get-Content -Raw (Join-Path $data "$j.json")) -replace '"generated": "[^"]*"', '"generated": "-"' |
            Set-Content -NoNewline -Encoding utf8 (Join-Path $dir "$j.json")
    }
    & $PakTool digests (Get-Pak).FullName | Sort-Object | Set-Content -Encoding ascii (Join-Path $dir "pak.digests")
}

Invoke-Build $New (Join-Path $out "cached")
$cache = Join-Path $data "build_cache.bin"
if (Test-Path $cache) { Copy-Item $cache (Join-Path $out "cached") }
$pak = Get-Pak
if ($pak -and $pak.FullName.StartsWith($Lab)) { Remove-Item $pak.FullName; Remove-Item -ErrorAction SilentlyContinue (Join-Path $data "pak_sources.tsv") }
foreach ($f in Get-ChildItem (Join-Path $out "pre") -File) {
    if ($f.Name -eq "costume_slots.ini") { Copy-Item $f.FullName $ini } else { Copy-Item $f.FullName $data }
}
Remove-Item -ErrorAction SilentlyContinue $cache
Invoke-Build $Old (Join-Path $out "full")
$kept = Join-Path $out "cached\build_cache.bin"
if (Test-Path $kept) { Copy-Item $kept $data }

"$Name`: cached $(Get-Content (Join-Path $out 'cached\build.txt')), full $(Get-Content (Join-Path $out 'full\build.txt'))"
Select-String -Path (Join-Path $out "cached\SF6_CostumeLoader.log") -Pattern "build cache" | ForEach-Object { $_.Line.Substring(22) }
$bad = 0
foreach ($f in "pak.digests", "registry.json", "costume_options.json", "outfits.json", "variants.json", "colour_owners.txt",
               "loose_probes.tsv", "costume_slots.ini") {
    $a = Join-Path $out "cached\$f"; $b = Join-Path $out "full\$f"
    $same = (Test-Path $a) -and (Test-Path $b) -and ((Get-FileHash $a).Hash -eq (Get-FileHash $b).Hash)
    if ($same) { "  same  $f" } else { "  DIFF  $f"; $bad = 1 }
}
exit $bad
