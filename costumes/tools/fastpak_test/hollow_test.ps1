<#
  hollow_test.ps1: the hollow cache files / hollow Manager archives, offline (see README.md, "Hollow cache files").

  Every lab lives under -Root (default C:\t\hollow\): a path outside it is refused before anything is written, deleted or run.
  The game folder is never a variable of this script: the game's re_chunk_000.pak is given as -BasePak, only to the loader's
  command line (--base-pak, read only). The template lab (-Template) has reframework\costume_mods with the archives (zip / 7z /
  rar) and reframework\data\SF6_Costumes_Data\loader; its "dlc" may be a junction to the game's (copied as a junction, removed
  as a junction: never followed).

    powershell -File hollow_test.ps1 -Template C:\t\hollow\lab2_ref -BasePak <game>\re_chunk_000.pak `
        -Exe <build>\costume_loader.exe -SlotsClean <build>\SF6_SlotsClean.exe -OldExe <v1.68.0 build>\costume_loader.exe `
        -Managed "Cammy\a.zip|Ken\b.rar|..." -Scenarios fingerprint,moved,oldloader,reinstall,incoff,undo,locked,skip,slotsclean
  -Variants "<archive under costume_mods, with />" -VariantLabels "label1|label2|..." gives the incoff scenario a mod whose
  variants are all turned off then on (its files are kept under a private hash, then used again).
  -Locked "<hand-dropped archive under costume_mods>" is the archive the locked scenario keeps open.
#>
param(
  [Parameter(Mandatory)][string]$Template,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Managed,
  [string]$OldExe = "",
  [string]$SlotsClean = "",
  [string]$Variants = "",
  [string]$VariantLabels = "",
  [string]$Locked = "",
  [string]$Root = "C:\t\hollow\",
  [string[]]$Scenarios = @("fingerprint","moved","reinstall","incoff","undo","locked","skip","slotsclean","oldloader")
)
$ErrorActionPreference = "Stop"
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
Assert-Under $Template
$Manifest = Join-Path (Split-Path $PSCommandPath) "pak_manifest.py"
$Runs = Join-Path $Root "runs"
New-Item -ItemType Directory -Force $Runs | Out-Null

function Remove-Lab([string]$lab) {
  Assert-Under $lab
  if (-not (Test-Path $lab)) { return }
  Get-ChildItem $lab -Force -Directory | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | ForEach-Object {
    Assert-Under $_.FullName
    cmd /c rmdir ('"' + $_.FullName + '"')       # a junction goes alone, its target is never visited
  }
  Remove-Item $lab -Recurse -Force
}
function New-Lab([string]$lab) {
  Assert-Under $lab
  Remove-Lab $lab
  robocopy $Template $lab /E /SJ /XD ".cache" /XF "re_chunk_000.pak.patch_*" "SF6_CostumeLoader.log" /NFL /NDL /NJH /NJS /NP | Out-Null
  $d = "$lab\reframework\data\SF6_Costumes_Data"
  foreach ($f in "registry.json","pak_sources.tsv","hollow_archives.txt","overdrive_installed.json","overdrive_needs_reinstall.json","outfits.json","variants.json","costume_options.json") { Remove-Item "$d\$f" -ErrorAction SilentlyContinue }
  [IO.File]::WriteAllText("$lab\reframework\costume_mods\settings.ini", "")
}
function Set-Managed([string]$lab) {
  Assert-Under $lab
  $items = @()
  foreach ($m in ($Managed -split "\|")) {
    $f = Get-Item "$lab\reframework\costume_mods\$m"
    $h = (Get-FileHash $f.FullName -Algorithm SHA256).Hash.ToLower()
    $items += ('{{"path":"costume_mods/{0}","size":{1},"mtime":"{2}","sha256":"{3}"}}' -f ($m -replace [regex]::Escape([string][char]92), '/'), $f.Length, $f.LastWriteTimeUtc.ToFileTimeUtc(), $h)
  }
  [IO.File]::WriteAllText("$lab\reframework\data\SF6_Costumes_Data\overdrive_installed.json", '{"version":1,"archives":[' + ($items -join ',') + ']}')
}
# One build of the lab by a loader executable. The registry's fingerprint is blanked (a build is forced) unless -Keep.
function Invoke-Build([string]$tag, [string]$lab, [string]$exe = $Exe, [switch]$Keep, $ini = $null) {
  Assert-Under $lab
  $data = "$lab\reframework\data\SF6_Costumes_Data"; $log = "$lab\SF6_CostumeLoader.log"
  if (-not $Keep -and (Test-Path "$data\registry.json")) {
    $t = [IO.File]::ReadAllText("$data\registry.json") -replace '"fingerprint": "[^"]*"', '"fingerprint": ""'
    [IO.File]::WriteAllText("$data\registry.json", $t)
  }
  if ($null -ne $ini) { [IO.File]::WriteAllText("$lab\reframework\costume_mods\settings.ini", $ini) }
  Remove-Item $log -ErrorAction SilentlyContinue
  & $exe $lab --base-pak $BasePak > (Join-Path $Runs "out_$tag.txt")
  $code = $LASTEXITCODE
  Copy-Item $log (Join-Path $Runs "log_$tag.txt") -ErrorAction SilentlyContinue
  $pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
  if ($pak) { python $Manifest $pak.FullName -o (Join-Path $Runs "man_$tag.txt") | Out-Null }
  return $code
}
function Compare-Ref([string]$tag) {
  $r = python $Manifest --compare (Join-Path $Runs "man_ref.txt") (Join-Path $Runs "man_$tag.txt")
  $same = ($r | Select-String "entries: IDENTICAL") -ne $null
  return $same
}
function Log-Has([string]$tag, [string]$pat) { return ((Select-String -Path (Join-Path $Runs "log_$tag.txt") -Pattern $pat -ErrorAction SilentlyContinue) -ne $null) }
function New-Base([string]$lab, [string]$tag, $ini = "") {
  New-Lab $lab; Set-Managed $lab
  Invoke-Build "${tag}_b1" $lab -ini $ini | Out-Null
  Invoke-Build "${tag}_b2" $lab | Out-Null
}
$results = @()
function Result([string]$name, [bool]$ok, [string]$detail = "") { $script:results += [pscustomobject]@{ scenario = $name; ok = $ok; detail = $detail }; "{0,-34} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }
function Header-Of([string]$lab) { $t = [IO.File]::ReadAllText("$lab\reframework\data\SF6_Costumes_Data\pak_sources.tsv"); $n = $t.IndexOf("`n"); return @($t.Substring(0, $n).Split("`t"), $t.Substring($n)) }
function Write-Header([string]$lab, $fields, [string]$rest) { [IO.File]::WriteAllText("$lab\reframework\data\SF6_Costumes_Data\pak_sources.tsv", ($fields -join "`t") + $rest) }

# the reference: the same mods, HollowCache=off (nothing emptied)
$refLab = Join-Path $Root "hlab_ref"
New-Base $refLab "ref" "HollowCache=off"
Copy-Item (Join-Path $Runs "man_ref_b2.txt") (Join-Path $Runs "man_ref.txt") -Force

foreach ($s in $Scenarios) {
  $lab = Join-Path $Root ("hlab_" + $s)
  switch ($s) {
    "fingerprint" {   # C1: the game's fingerprint and the pak's name in the list's header change (an update, a DLC, Fluffy, a move)
      New-Base $lab "fp"
      $h, $rest = Header-Of $lab
      $h[1] = "CHANGED-FINGERPRINT"; $h[2] = "re_chunk_000.pak.patch_099.pak"; Write-Header $lab $h $rest
      $code = Invoke-Build "fp_x" $lab
      Result "fingerprint changed" ($code -eq 0 -and (Compare-Ref "fp_x") -and -not (Test-Path "$lab\reframework\data\SF6_Costumes_Data\overdrive_needs_reinstall.json")) "no mod left out, entries = the reference"
    }
    "moved" {   # C1: the pak at another number with no rebuild (the stage loader moves it up)
      New-Base $lab "mv"
      Rename-Item "$lab\re_chunk_000.pak.patch_001.pak" "re_chunk_000.pak.patch_002.pak"
      $code = Invoke-Build "mv_x" $lab
      Result "pak moved to another number" ($code -eq 0 -and (Compare-Ref "mv_x") -and -not (Test-Path "$lab\reframework\data\SF6_Costumes_Data\overdrive_needs_reinstall.json")) "entries = the reference"
    }
    "oldloader" {   # C3: v1.68.0 (no guard) on a hollow lab: no zeros in its pak, no crash
      if (-not $OldExe) { Result "old loader" $false "no -OldExe"; continue }
      New-Base $lab "old"
      $code = Invoke-Build "old_x" $lab $OldExe
      $a = @{}; Get-Content (Join-Path $Runs "man_old_x.txt") | Select-Object -Skip 1 | ForEach-Object { $f = $_ -split " "; $a[$f[0]] = ($f | Select-Object -Last 1) }
      $r = @{}; Get-Content (Join-Path $Runs "man_ref.txt") | Select-Object -Skip 1 | ForEach-Object { $f = $_ -split " "; $r[$f[0]] = ($f | Select-Object -Last 1) }
      $bad = ($a.Keys | Where-Object { $r.ContainsKey($_) -and $r[$_] -ne $a[$_] }).Count
      $miss = ($r.Keys | Where-Object { -not $a.ContainsKey($_) }).Count
      Result "v1.68.0 loader on a hollow lab" ($code -eq 0 -and $bad -eq 0) "entries with other bytes: $bad (must be 0), entries missing (mods it could not unpack): $miss"
    }
    "reinstall" {   # H1: the same archive file put back (same path, size, date): no longer hollow
      New-Base $lab "ri"
      $first = ($Managed -split "\|")[0]
      Copy-Item (Join-Path $Template "reframework\costume_mods\$first") "$lab\reframework\costume_mods\$first" -Force
      $code = Invoke-Build "ri_x" $lab
      Result "same archive reinstalled" ($code -eq 0 -and (Compare-Ref "ri_x") -and (Log-Has "ri_x" "whole archive again")) "listed as whole again, entries = the reference"
    }
    "incoff" {   # H3: IncrementalPak=off, a mod's variants all off then on
      if (-not $Variants) { Result "IncrementalPak=off" $false "no -Variants"; continue }
      New-Base $lab "io"
      $data = "$lab\reframework\data\SF6_Costumes_Data"
      $orig = [IO.File]::ReadAllText("$data\variant_choices.json")
      $off = @{}; foreach ($l in ($VariantLabels -split "\|")) { $off[$l] = $false }
      $j = $orig | ConvertFrom-Json
      $j.archives | Add-Member -NotePropertyName $Variants -NotePropertyValue ([pscustomobject]$off) -Force
      [IO.File]::WriteAllText("$data\variant_choices.json", ($j | ConvertTo-Json -Depth 6))
      Invoke-Build "io_off" $lab -ini "IncrementalPak=off" | Out-Null
      $kept = Log-Has "io_off" "no game path uses now are kept in the pak"
      [IO.File]::WriteAllText("$data\variant_choices.json", $orig)
      $code = Invoke-Build "io_on" $lab
      Result "IncrementalPak=off, variants off/on" ($kept -and $code -eq 0 -and (Compare-Ref "io_on") -and -not (Test-Path "$data\overdrive_needs_reinstall.json")) "kept entries while off, entries = the reference once on"
    }
    "undo" {   # H4: a hollow archive out of the scan (Undo window, renamed): its folder and its bytes stay
      New-Base $lab "un"
      $first = ($Managed -split "\|")[0]
      $a = "$lab\reframework\costume_mods\$first"
      $held = "$lab\SF6_Manager_removed\1"; New-Item -ItemType Directory -Force $held | Out-Null
      Move-Item $a "$held\held.zip"
      Invoke-Build "un_out" $lab | Out-Null
      $stay = (Get-ChildItem "$lab\reframework\costume_mods\.cache" -Directory | Where-Object { Test-Path "$($_.FullName)\.hcomplete" }).Count
      Move-Item "$held\held.zip" $a
      $c1 = Invoke-Build "un_back" $lab
      $okUndo = ($c1 -eq 0 -and (Compare-Ref "un_back") -and $stay -ge 1)
      $b = "$lab\reframework\costume_mods\renamed by hand.zip"
      Move-Item $a $b
      Invoke-Build "un_ren" $lab | Out-Null
      Move-Item $b $a
      $c2 = Invoke-Build "un_ren_back" $lab
      Result "hollow archive out of the scan / renamed" ($okUndo -and $c2 -eq 0 -and (Compare-Ref "un_ren_back")) "hollow folders kept: $stay, back in place: entries = the reference"
    }
    "locked" {   # H2: everything read again while a hand-dropped archive cannot be read: no empty entry, its mod left out, the rest builds
      if (-not $Locked) { Result "read failure" $false "no -Locked"; continue }
      New-Base $lab "lk"
      $h, $rest = Header-Of $lab; $h[1] = "OTHER"; Write-Header $lab $h $rest
      $arc = "$lab\reframework\costume_mods\$Locked"; Assert-Under $arc
      $fs = [IO.File]::Open($arc, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
      try { $code = Invoke-Build "lk_x" $lab } finally { $fs.Close() }
      $empty = (Get-Content (Join-Path $Runs "man_lk_x.txt") | Select-String " cs=0 ds=0 ").Count
      $left = Log-Has "lk_x" "build starts again without them"
      $c2 = Invoke-Build "lk_free" $lab
      Result "read failure (archive locked)" ($code -eq 0 -and $left -and $empty -eq 0 -and $c2 -eq 0 -and (Compare-Ref "lk_free")) "mod left out, 0 empty entries, back once free: entries = the reference"
    }
    "skip" {   # M1: the lock was not given: no build while hollow files exist
      New-Base $lab "sk"
      $before = (Get-FileHash (Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Select-Object -First 1).FullName).Hash
      $env:SF6_COSTUME_TEST_SKIP_UNLOCKED = "1"
      try { Invoke-Build "sk_x" $lab -Keep | Out-Null } finally { Remove-Item Env:\SF6_COSTUME_TEST_SKIP_UNLOCKED }
      $after = (Get-FileHash (Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Select-Object -First 1).FullName).Hash
      Result "lock timed out: no build" ($before -eq $after -and (Log-Has "sk_x" "paks lock was not given")) "pak unchanged, one log line"
    }
    "slotsclean" {   # C2
      if (-not $SlotsClean) { Result "SlotsClean" $false "no -SlotsClean"; continue }
      New-Base $lab "sc"
      [IO.File]::WriteAllText("$lab\re_chunk_000.pak", "dummy")       # SlotsClean wants a game folder
      $dry = (& $SlotsClean $lab --dry-run | Out-String)
      $none = (cmd /c ('echo no| "' + $SlotsClean + '" "' + $lab + '"') | Out-String)
      $stayed = (Test-Path "$lab\re_chunk_000.pak.patch_001.pak") -and (Test-Path "$lab\reframework\data\SF6_Costumes_Data\pak_sources.tsv")
      $yes = (cmd /c ('echo YES| "' + $SlotsClean + '" "' + $lab + '"') | Out-String)
      $gone = -not (Test-Path "$lab\re_chunk_000.pak.patch_001.pak")
      Result "SlotsClean refuses, then confirmed" (($dry -match "WARNING") -and ($none -match "Stopped") -and $stayed -and $gone -and ($yes -match "cannot be rebuilt")) "lists the archives, nothing deleted without YES"
    }
  }
  if ($s -ne "slotsclean") { }
}
"`n" + ($results | Where-Object { -not $_.ok }).Count + " failed of " + $results.Count
foreach ($s in $Scenarios) { Remove-Lab (Join-Path $Root ("hlab_" + $s)) }
Remove-Lab $refLab
