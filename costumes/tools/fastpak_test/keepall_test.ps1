<#
  keepall_test.ps1: the Manager's "keep the mods already in the folders only in the pak" against the loader's "Up to date" start,
  offline (see README.md, "Archives installed by the Manager"). Not shipped.

  A lab under -Root (default C:\t\keepall\) is copied from -Template (a lab as hollow_test.ps1's: reframework\costume_mods with
  archives, SF6_Costumes_Data\loader, a "dlc" junction); a path outside -Root is refused before anything is written or deleted.
  The game folder is never a variable: its re_chunk_000.pak is -BasePak, given to the loader's command line only (--base-pak, read only).

    powershell -File keepall_test.ps1 -Template C:\t\hollow\lab2_ref -BasePak <game>\re_chunk_000.pak `
        -Exe <build>\costume_loader.exe -Manager <build>\SF6_OVERDRIVE_Manager.exe

  1. two builds of the lab (nothing recorded: the archives stay whole, their caches are emptied);
  2. the Manager (--keep-existing --game <lab>, test env under -Root) records the archives found;
  3. the loader starts again, nothing changed: "Up to date" is logged, the recorded archives are emptied (sparse, same size and dates),
     the pak and registry.json are byte for byte the same;
  4. a third start does nothing more (no hollowing line);
  5. a forced build (fingerprint blanked) from the emptied archives gives the same entries as step 1's pak, nothing left out.
#>
param(
  [Parameter(Mandatory)][string]$Template,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Manager,
  [string]$Root = "C:\t\keepall\"
)
$ErrorActionPreference = "Stop"
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
$Manifest = Join-Path (Split-Path $PSCommandPath) "pak_manifest.py"
$Runs = Join-Path $Root "runs"
$lab = Join-Path $Root "lab"
Assert-Under $lab; Assert-Under $Runs
New-Item -ItemType Directory -Force $Runs | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$cm = "$lab\reframework\costume_mods"

function Remove-Lab([string]$l) {
  Assert-Under $l
  if (-not (Test-Path $l)) { return }
  Get-ChildItem $l -Force -Directory | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | ForEach-Object {
    Assert-Under $_.FullName
    cmd /c rmdir ('"' + $_.FullName + '"')
  }
  Remove-Item $l -Recurse -Force
}
function Invoke-Build([string]$tag, [switch]$Keep) {
  if (-not $Keep -and (Test-Path "$data\registry.json")) {
    $t = [IO.File]::ReadAllText("$data\registry.json") -replace '"fingerprint": "[^"]*"', '"fingerprint": ""'
    [IO.File]::WriteAllText("$data\registry.json", $t)
  }
  $log = "$lab\SF6_CostumeLoader.log"
  Remove-Item $log -ErrorAction SilentlyContinue
  & $Exe $lab --base-pak $BasePak > (Join-Path $Runs "out_$tag.txt")
  $code = $LASTEXITCODE
  Copy-Item $log (Join-Path $Runs "log_$tag.txt") -ErrorAction SilentlyContinue
  $pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
  if ($pak) { python $Manifest $pak.FullName -o (Join-Path $Runs "man_$tag.txt") | Out-Null }
  return $code
}
function Log-Has([string]$tag, [string]$pat) { return ((Select-String -Path (Join-Path $Runs "log_$tag.txt") -Pattern $pat -ErrorAction SilentlyContinue) -ne $null) }
function Pak-Hash { $p = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1; return (Get-FileHash $p.FullName -Algorithm SHA256).Hash }
$results = @()
function Result([string]$name, [bool]$ok, [string]$detail = "") { $script:results += [pscustomobject]@{ ok = $ok }; "{0,-44} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }

Remove-Lab $lab
robocopy $Template $lab /E /SJ /XD ".cache" /XF "re_chunk_000.pak.patch_*" "SF6_CostumeLoader.log" /NFL /NDL /NJH /NJS /NP | Out-Null
foreach ($f in "registry.json","pak_sources.tsv","hollow_archives.txt","overdrive_installed.json","overdrive_needs_reinstall.json","outfits.json","variants.json","costume_options.json") { Remove-Item "$data\$f" -ErrorAction SilentlyContinue }
[IO.File]::WriteAllText("$cm\settings.ini", "")

# 1
$c1 = Invoke-Build "ka_b1"; $c2 = Invoke-Build "ka_b2"
Copy-Item (Join-Path $Runs "man_ka_b2.txt") (Join-Path $Runs "man_ka_ref.txt") -Force
$archives = Get-ChildItem $cm -Recurse -File -Include *.zip,*.rar,*.7z | Where-Object { $_.FullName -notlike "*\.cache\*" }
$before = @{}; foreach ($a in $archives) { $before[$a.FullName] = @($a.Length, $a.LastWriteTimeUtc.ToFileTimeUtc()) }
Result "two builds, nothing recorded" ($c1 -eq 0 -and $c2 -eq 0 -and -not (Test-Path "$data\overdrive_installed.json")) ("{0} archives whole" -f $archives.Count)
$whole = ($archives | Where-Object { $_.Length -gt 65536 -and (-not ($_.Attributes -band [IO.FileAttributes]::SparseFile)) }).Count
Result "archives are whole" ($whole -eq $archives.Count) "$whole of $($archives.Count)"
$hashPak = Pak-Hash; $regHash = (Get-FileHash "$data\registry.json" -Algorithm SHA256).Hash

# 2
$env:SF6_OVERDRIVE_PROFILE = Join-Path $Root "profile"; $env:SF6_MODSORTER_SETTINGS = Join-Path $Root "settings"; $env:SF6_MANAGER_FAKE_BIN = Join-Path $Root "bin"
foreach ($e in $env:SF6_OVERDRIVE_PROFILE, $env:SF6_MODSORTER_SETTINGS, $env:SF6_MANAGER_FAKE_BIN) { Assert-Under $e }
New-Item -ItemType Directory -Force $env:SF6_OVERDRIVE_PROFILE, $env:SF6_MANAGER_FAKE_BIN | Out-Null
$outf = Join-Path $Runs "out_manager.txt"
Start-Process -FilePath $Manager -ArgumentList "--keep-existing","--game",("`"" + $lab + "`"") -Wait -NoNewWindow -RedirectStandardOutput $outf
$out = (Get-Content $outf -Raw).Trim()
$recorded = (([IO.File]::ReadAllText("$data\overdrive_installed.json") | ConvertFrom-Json).archives).Count
Result "Manager records the archives" ($recorded -gt 0 -and ("$out" -match "keep_existing $recorded")) "$out"

# 3
$c3 = Invoke-Build "ka_up" -Keep
$emptied = 0; $bad = 0
foreach ($k in $before.Keys) {
  $f = Get-Item $k
  if (-not ($f.Attributes -band [IO.FileAttributes]::SparseFile)) { continue }
  $emptied++
  if ($f.Length -ne $before[$k][0] -or $f.LastWriteTimeUtc.ToFileTimeUtc() -ne $before[$k][1]) { $bad++ }
}
Result "Up to date logged, archives emptied" ($c3 -eq 0 -and (Log-Has "ka_up" "Up to date \(fingerprint") -and (Log-Has "ka_up" "hollowed at an up-to-date start") -and $emptied -eq $recorded) "$emptied of $recorded recorded archives emptied"
Result "size and dates unchanged" ($bad -eq 0 -and $emptied -gt 0) "$bad changed"
Result "pak and registry untouched" ((Pak-Hash) -eq $hashPak -and (Get-FileHash "$data\registry.json" -Algorithm SHA256).Hash -eq $regHash) "same bytes"
$lines = @(Get-Content "$data\hollow_archives.txt").Count
Result "hollow_archives.txt lists them" ($lines -eq $emptied) "$lines lines"

# 4
$c4 = Invoke-Build "ka_up2" -Keep
Result "third start: nothing more" ($c4 -eq 0 -and (Log-Has "ka_up2" "Up to date \(fingerprint") -and -not (Log-Has "ka_up2" "up-to-date start")) "Up to date, no hollowing line"

# 5
$c5 = Invoke-Build "ka_forced"
$r = python $Manifest --compare (Join-Path $Runs "man_ka_ref.txt") (Join-Path $Runs "man_ka_forced.txt")
$same = ($r | Select-String "entries: IDENTICAL") -ne $null
Result "forced build from the emptied archives" ($c5 -eq 0 -and $same -and -not (Test-Path "$data\overdrive_needs_reinstall.json")) "entries = step 1's pak, nothing left out"
$failed = @($results | Where-Object { -not $_.ok }).Count
"`n$failed failed of $($results.Count)"
exit $(if ($failed) { 1 } else { 0 })
