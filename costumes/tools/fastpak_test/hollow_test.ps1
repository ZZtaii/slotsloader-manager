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

  The pak is the only copy of the hollow archives' bytes (13/12): what the pak still holds is never destroyed, a hollow archive whose
  bytes are found nowhere is left out and listed ("gone": the game's box, the Manager), the list and the pak are never out of step.
    listlost      pak_sources.tsv deleted: nothing maps the pak, its bytes may be there: no build (pak, registry the same bytes), the
                  archives listed as gone; the list put back: entries = the reference
    listheader    the list's header names another size and date: its entries are checked against the pak's table, entries = the reference
    pakdate       the pak's date changed (the list no longer names it): the same
    listsave      the new list cannot be saved (a folder in the way of pak_sources.tsv.tmp), the pak updated in place: exit 1, pak, list
                  and registry the same bytes, no undo file left; once it can be saved: entries = the reference
    listsave_anew the same with InPlacePak=off (the pak written anew)
    killlist      the run ends once the new list is saved, before the pak goes live (SF6_COSTUME_TEST_STOP=list), in place: the undo
                  puts the pak back (same bytes, SF6_SlotsClean --dry-run), the next start takes the old list back, entries = the reference
    killlist_anew the same written anew: the pak in place never changed
    killlive      the run ends once the new pak is renamed in place (SF6_COSTUME_TEST_STOP=live, written anew): the next start keeps the
                  new pak and its list, entries = the reference
    killtable     the run ends in the middle of the table of an update in place (SF6_PAK_TEST_STOP=table): entries = the reference next
    normal        a build in place, then one written anew: entries = the reference, no undo file, no pak_sources.prev.tsv, nothing listed
    gonelist      the first managed archive's lines taken out of the list (its files no longer in the pak): left out and listed as
                  gone, every other mod built (entries = a lab without that archive)
    cachegone     the first managed archive's cache folder deleted: the same
    nopak         the pak and its list deleted: nothing left to keep, the build runs without the hollow archives and lists them
    oldlist       an older loader's overdrive_needs_reinstall.json ({archive, mod, why}: no "gone", v1.69.0 to v1.73.3) at an "Up to date"
                  start (13/12): one naming a mod the pak holds is deleted; one naming a mod really gone is written again in this format
                  ("gone", the display name); pak, list and registry the same bytes; the next start leaves the file as it is; the same
                  when the pak only moves to another number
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
  [string[]]$Scenarios = @("fingerprint","moved","reinstall","incoff","undo","locked","skip","slotsclean","oldloader",
                           "listlost","listheader","pakdate","listsave","listsave_anew","killlist","killlist_anew","killlive","killtable",
                           "normal","gonelist","cachegone","nopak","oldlist")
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
function Pak-Of([string]$lab) { $p = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*" | Where-Object { $_.Name -match '\.pak$' } | Sort-Object Name | Select-Object -Last 1; if ($p) { $p.FullName } else { "" } }
function Hash-Of([string]$f) { if ($f -and (Test-Path $f)) { (Get-FileHash $f -Algorithm SHA256).Hash } else { "none" } }
function Blank-Fp([string]$lab) {
  $r = "$lab\reframework\data\SF6_Costumes_Data\registry.json"
  [IO.File]::WriteAllText($r, ([IO.File]::ReadAllText($r) -replace '"fingerprint": "[^"]*"', '"fingerprint": ""'))
}
# The pak, its list and the registry: what a build that must not run leaves exactly as they were
function Snap([string]$lab) {
  $d = "$lab\reframework\data\SF6_Costumes_Data"
  return "pak=" + (Hash-Of (Pak-Of $lab)) + " list=" + (Hash-Of "$d\pak_sources.tsv") + " reg=" + (Hash-Of "$d\registry.json")
}
function Listed([string]$lab) {
  $f = "$lab\reframework\data\SF6_Costumes_Data\overdrive_needs_reinstall.json"
  if (-not (Test-Path $f)) { return 0 }
  return @(([IO.File]::ReadAllText($f) | ConvertFrom-Json).mods).Count
}
# The display names of the mods listed as gone (the game's box, the Manager's red line), joined by "|"
function Gone-Names([string]$lab) {
  $f = "$lab\reframework\data\SF6_Costumes_Data\overdrive_needs_reinstall.json"
  if (-not (Test-Path $f)) { return "" }
  return (@(([IO.File]::ReadAllText($f) | ConvertFrom-Json).mods | Where-Object { $_.gone -eq $true } | ForEach-Object { $_.name }) -join "|")
}
# The first managed archive's display name, as the loader writes it (mod_display_name)
function First-Name { $n = [IO.Path]::GetFileNameWithoutExtension((Split-Path (($Managed -split "\|")[0]) -Leaf)); return ($n -replace '(-\d+){2,}$', '').TrimEnd(' ', '-', '_') }
# A reference without the first managed archive (HollowCache=off): the pak a build that leaves it out must make
$script:refNoFirst = $false
function Ref-NoFirst {
  if ($script:refNoFirst) { return }
  $l = Join-Path $Root "hlab_ref_nofirst"
  New-Lab $l
  $first = ($Managed -split "\|")[0]
  Remove-Item "$l\reframework\costume_mods\$first"
  $keep = $Managed; $script:Managed = (($Managed -split "\|") | Select-Object -Skip 1) -join "|"
  try { Set-Managed $l } finally { $script:Managed = $keep }
  Invoke-Build "ref_nofirst" $l -ini "HollowCache=off" | Out-Null
  Remove-Lab $l
  $script:refNoFirst = $true
}
function Same-As-NoFirst([string]$tag) {
  $r = python $Manifest --compare (Join-Path $Runs "man_ref_nofirst.txt") (Join-Path $Runs "man_$tag.txt")
  return ($r | Select-String "entries: IDENTICAL") -ne $null
}
# The first managed archive's lines taken out of pak_sources.tsv (the pak no longer holds its files as far as the list knows)
function Drop-First-From-List([string]$lab) {
  $fn = Split-Path (($Managed -split "\|")[0]) -Leaf
  $safe = (($fn.ToCharArray() | ForEach-Object { if ($_ -match '[A-Za-z0-9._-]') { $_ } else { '_' } }) -join '')
  $safe = $safe.Substring(0, [Math]::Min(24, $safe.Length)).ToLower() + "_"
  $f = "$lab\reframework\data\SF6_Costumes_Data\pak_sources.tsv"
  $lines = [IO.File]::ReadAllText($f) -split "`n"
  $kept = @($lines[0]) + @($lines | Select-Object -Skip 1 | Where-Object { -not $_.Contains("\.cache\$safe") })
  [IO.File]::WriteAllText($f, ($kept -join "`n"))
  return $lines.Count - $kept.Count
}
function No-Leftovers([string]$lab) {
  $p = Pak-Of $lab
  return -not (Test-Path "$p.undo") -and -not (Test-Path "$p.tmp") -and -not (Test-Path "$lab\reframework\data\SF6_Costumes_Data\pak_sources.prev.tsv")
}
function Stop-Run([string]$tag, [string]$lab, [string]$var, [string]$where, $ini = $null) {
  Set-Item "Env:\$var" $where
  try { $c = Invoke-Build $tag $lab -Keep -ini $ini } finally { Remove-Item "Env:\$var" }
  return $c
}
# SF6_SlotsClean --dry-run reads every patch pak (classify_patch_pak): an update in place cut short is undone
function Undo-Now([string]$lab) {
  if (-not $SlotsClean) { return $false }
  [IO.File]::WriteAllText("$lab\re_chunk_000.pak", "dummy")
  & $SlotsClean $lab --dry-run | Out-Null
  Remove-Item "$lab\re_chunk_000.pak"
  return $true
}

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
    "listlost" {   # the list of the pak gone: the pak is the only copy, nothing is built
      New-Base $lab "ll"
      $d = "$lab\reframework\data\SF6_Costumes_Data"
      Blank-Fp $lab
      Copy-Item "$d\pak_sources.tsv" "$lab\list_aside.tsv"; Remove-Item "$d\pak_sources.tsv"
      $before = Snap $lab
      $code = Invoke-Build "ll_x" $lab -Keep
      $same = (Snap $lab) -eq $before; $n = Listed $lab
      $gone = Gone-Names $lab
      Copy-Item "$lab\list_aside.tsv" "$d\pak_sources.tsv"
      $c2 = Invoke-Build "ll_back" $lab
      Result "list lost: no build (bytes still in the pak)" ($code -eq 0 -and $same -and $n -ge 1 -and $gone.Contains((First-Name)) -and (Log-Has "ll_x" "^\[.*\] No build") -and $c2 -eq 0 -and (Compare-Ref "ll_back") -and (Listed $lab) -eq 0) "pak + registry the same bytes, gone: $gone; list back: entries = the reference"
    }
    "listheader" {   # the list names another pak (size, date): its entries checked against the pak's table
      New-Base $lab "lh"
      $h, $rest = Header-Of $lab
      $h[3] = "12345"; $h[4] = "67890"; Write-Header $lab $h $rest
      $code = Invoke-Build "lh_x" $lab
      Result "list header names another pak" ($code -eq 0 -and (Log-Has "lh_x" "found in the pak's own table, read from there") -and (Compare-Ref "lh_x") -and (Listed $lab) -eq 0) "entries = the reference, nothing listed"
    }
    "pakdate" {   # the pak's date changed: the same
      New-Base $lab "pd"
      $p = Get-Item (Pak-Of $lab); $p.LastWriteTime = $p.LastWriteTime.AddHours(-3)
      $code = Invoke-Build "pd_x" $lab
      Result "pak date changed" ($code -eq 0 -and (Log-Has "pd_x" "found in the pak's own table, read from there") -and (Compare-Ref "pd_x") -and (Listed $lab) -eq 0) "entries = the reference, nothing listed"
    }
    { $_ -in "listsave", "listsave_anew" } {   # the new list cannot be saved: nothing changes
      $anew = $s -eq "listsave_anew"
      $ini = if ($anew) { "InPlacePak=off" } else { "" }
      New-Base $lab $s
      $d = "$lab\reframework\data\SF6_Costumes_Data"
      [IO.File]::WriteAllText("$lab\reframework\costume_mods\settings.ini", $ini)
      Blank-Fp $lab
      $before = Snap $lab
      New-Item -ItemType Directory "$d\pak_sources.tsv.tmp" | Out-Null
      $code = Invoke-Build "${s}_x" $lab -Keep
      $same = (Snap $lab) -eq $before; $clean = No-Leftovers $lab
      Remove-Item "$d\pak_sources.tsv.tmp"
      $c2 = Invoke-Build "${s}_back" $lab -Keep
      Result "list save fails ($(if ($anew) { 'written anew' } else { 'in place' }))" ($code -eq 1 -and $same -and $clean -and (Log-Has "${s}_x" "ERROR: could not write .*pak_sources") -and $c2 -eq 0 -and (Compare-Ref "${s}_back") -and (Listed $lab) -eq 0) "exit $code, pak + list + registry the same bytes, no undo / tmp / prev left; then entries = the reference"
    }
    { $_ -in "killlist", "killlist_anew" } {   # cut short between the new list and the pak going live
      $anew = $s -eq "killlist_anew"
      $ini = if ($anew) { "InPlacePak=off" } else { "" }
      New-Base $lab $s
      $d = "$lab\reframework\data\SF6_Costumes_Data"
      [IO.File]::WriteAllText("$lab\reframework\costume_mods\settings.ini", $ini)
      Blank-Fp $lab
      $pak0 = Hash-Of (Pak-Of $lab)
      $code = Stop-Run "${s}_x" $lab "SF6_COSTUME_TEST_STOP" "list"
      $prev = Test-Path "$d\pak_sources.prev.tsv"
      if (-not $anew) { $undo = (Test-Path ((Pak-Of $lab) + ".undo")) -and (Undo-Now $lab) } else { $undo = Test-Path ((Pak-Of $lab) + ".tmp") }
      $pakSame = (Hash-Of (Pak-Of $lab)) -eq $pak0
      $c2 = Invoke-Build "${s}_next" $lab -Keep
      Result "cut after the list ($(if ($anew) { 'written anew' } else { 'in place' }))" ($code -eq 77 -and $prev -and $undo -and $pakSame -and $c2 -eq 0 -and (Log-Has "${s}_next" "list of the pak in place taken back") -and -not (Log-Has "${s}_next" "No build") -and (Compare-Ref "${s}_next") -and (No-Leftovers $lab) -and (Listed $lab) -eq 0) "exit $code, the old pak's bytes: $pakSame, old list taken back, then entries = the reference"
    }
    "killlive" {   # cut short once the new pak is in place (written anew), before the registry
      New-Base $lab "kv"
      Blank-Fp $lab
      $code = Stop-Run "kv_x" $lab "SF6_COSTUME_TEST_STOP" "live" "InPlacePak=off"
      $c2 = Invoke-Build "kv_next" $lab -Keep
      Result "cut after the pak went live" ($code -eq 77 -and $c2 -eq 0 -and -not (Log-Has "kv_next" "No build") -and -not (Log-Has "kv_next" "own table") -and (Compare-Ref "kv_next") -and (No-Leftovers $lab) -and (Listed $lab) -eq 0) "exit $code, the new pak and its list kept, entries = the reference"
    }
    "killtable" {   # cut short in the middle of the table of an update in place
      New-Base $lab "kt"
      Blank-Fp $lab
      $pak0 = Hash-Of (Pak-Of $lab)
      $code = Stop-Run "kt_x" $lab "SF6_PAK_TEST_STOP" "table"
      $undone = Undo-Now $lab; $pakSame = (Hash-Of (Pak-Of $lab)) -eq $pak0
      $c2 = Invoke-Build "kt_next" $lab -Keep
      Result "cut in the middle of the table" ($code -eq 77 -and $undone -and $pakSame -and $c2 -eq 0 -and -not (Log-Has "kt_next" "No build") -and (Compare-Ref "kt_next") -and (No-Leftovers $lab) -and (Listed $lab) -eq 0) "exit $code, the old pak's bytes: $pakSame, then entries = the reference"
    }
    "normal" {   # the usual builds: in place, then written anew
      New-Base $lab "nm"
      $c1 = Invoke-Build "nm_in" $lab
      $ok1 = $c1 -eq 0 -and (Log-Has "nm_in" "updated .* in place") -and (Compare-Ref "nm_in") -and (No-Leftovers $lab) -and (Listed $lab) -eq 0
      $c2 = Invoke-Build "nm_anew" $lab -ini "InPlacePak=off"
      $ok2 = $c2 -eq 0 -and (Log-Has "nm_anew" "  wrote ") -and (Compare-Ref "nm_anew") -and (No-Leftovers $lab) -and (Listed $lab) -eq 0
      Result "normal builds (in place, anew)" ($ok1 -and $ok2) "in place: $ok1, written anew: $ok2"
    }
    "gonelist" {   # a hollow archive's files no longer in the pak (its lines gone from the list): left out, every other mod built, listed
      Ref-NoFirst
      New-Base $lab "gl"
      $dropped = Drop-First-From-List $lab
      $code = Invoke-Build "gl_x" $lab
      $gone = Gone-Names $lab
      Result "a hollow archive really gone" ($code -eq 0 -and $dropped -gt 0 -and $gone -eq (First-Name) -and -not (Log-Has "gl_x" "No build") -and (Same-As-NoFirst "gl_x") -and (No-Leftovers $lab)) "$dropped lines dropped; gone: $gone; entries = a lab without it"
    }
    "cachegone" {   # a hollow archive's cache folder deleted: what the pak holds of it cannot be used: left out, the rest built, listed
      Ref-NoFirst
      New-Base $lab "cg"
      $fn = Split-Path (($Managed -split "\|")[0]) -Leaf
      $safe = (($fn.ToCharArray() | ForEach-Object { if ($_ -match '[A-Za-z0-9._-]') { $_ } else { '_' } }) -join '')
      $safe = $safe.Substring(0, [Math]::Min(24, $safe.Length))
      $folder = Get-ChildItem "$lab\reframework\costume_mods\.cache" -Directory | Where-Object { $_.Name.StartsWith($safe + "_") } | Select-Object -First 1
      Assert-Under $folder.FullName
      Remove-Item $folder.FullName -Recurse -Force
      $code = Invoke-Build "cg_x" $lab
      $gone = Gone-Names $lab
      Result "cache folder of a hollow archive gone" ($code -eq 0 -and $gone -eq (First-Name) -and (Log-Has "cg_x" "cache folder gone") -and -not (Log-Has "cg_x" "No build") -and (Same-As-NoFirst "cg_x")) "gone: $gone; entries = a lab without it"
    }
    "nopak" {   # no pak of ours left: nothing to keep, the build runs without the hollow archives
      New-Base $lab "np"
      Remove-Item (Pak-Of $lab); Remove-Item "$lab\reframework\data\SF6_Costumes_Data\pak_sources.tsv"
      $code = Invoke-Build "np_x" $lab
      Result "no pak left" ($code -eq 0 -and (Pak-Of $lab) -ne "" -and (Listed $lab) -ge 1 -and -not (Log-Has "np_x" "No build")) "built, the hollow archives listed"
    }
    "oldlist" {   # an older loader's file at an "Up to date" start: written again in this format (the game's box and the Manager read "gone")
      New-Base $lab "ol"
      $f = "$lab\reframework\data\SF6_Costumes_Data\overdrive_needs_reinstall.json"
      $second = (($Managed -split "\|")[1]) -replace '\\', '/'
      # 1. naming a mod the pak holds (built, hollow): nothing gone, the file goes
      [IO.File]::WriteAllText($f, '{"version":1,"mods":[{"archive":"costume_mods/' + $second + '","mod":"' + (Split-Path $second -Leaf) + '","why":"hollow files not in the previous pak"}]}')
      $before = Snap $lab
      $c1 = Invoke-Build "ol_none" $lab -Keep
      $ok1 = $c1 -eq 0 -and (Log-Has "ol_none" "^\[.*\] Up to date") -and (Log-Has "ol_none" "of an older loader written again .*: 0 mod") -and -not (Test-Path $f) -and (Snap $lab) -eq $before
      # 2. the first managed archive really gone (its lines out of the list: a build leaves it out), its file then put in the older format
      $dropped = Drop-First-From-List $lab
      $cg = Invoke-Build "ol_gone" $lab
      $built = Gone-Names $lab
      $old = @(([IO.File]::ReadAllText($f) | ConvertFrom-Json).mods | ForEach-Object { '{"archive":"' + $_.archive + '","mod":"' + $_.mod + '","why":"' + $_.why + '"}' })
      [IO.File]::WriteAllText($f, '{"version":1,"mods":[' + ($old -join ',') + ']}')
      $before = Snap $lab
      $c2 = Invoke-Build "ol_x" $lab -Keep
      $gone = Gone-Names $lab
      $ms = [double]::MaxValue
      $m = Select-String -Path (Join-Path $Runs "log_ol_x.txt") -Pattern "of an older loader written again .* in ([0-9.]+) ms" | Select-Object -First 1
      if ($m) { $ms = [double]::Parse($m.Matches[0].Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture) }
      $ok2 = $cg -eq 0 -and $c2 -eq 0 -and $dropped -gt 0 -and $built -eq (First-Name) -and $old.Count -ge 1 -and (Log-Has "ol_x" "^\[.*\] Up to date") -and $gone -eq (First-Name) -and (Snap $lab) -eq $before -and $ms -lt 1000
      # 3. the next start: a file of this format, left as it is
      $h = Hash-Of $f
      $c3 = Invoke-Build "ol_again" $lab -Keep
      $ok3 = $c3 -eq 0 -and (Log-Has "ol_again" "^\[.*\] Up to date") -and (Hash-Of $f) -eq $h -and -not (Log-Has "ol_again" "older loader")
      # 4. the same older file while the pak only moves to another number (the other "Up to date" start)
      [IO.File]::WriteAllText($f, '{"version":1,"mods":[' + ($old -join ',') + ']}')
      $p = Pak-Of $lab; Rename-Item $p ($p -replace 'patch_001', 'patch_002')
      $c4 = Invoke-Build "ol_moved" $lab -Keep
      $ok4 = $c4 -eq 0 -and (Log-Has "ol_moved" "^\[.*\] Up to date \(fingerprint match\), .* moved to") -and (Gone-Names $lab) -eq (First-Name) -and (Pak-Of $lab) -eq $p
      Result "older needs_reinstall file, up-to-date start" ($ok1 -and $ok2 -and $ok3 -and $ok4) "nothing gone -> file deleted: $ok1; gone: '$gone' written again in $ms ms: $ok2; next start leaves it: $ok3; pak moved: $ok4"
    }
  }
  Remove-Lab $lab   # one lab at a time on the disk
}
"`n" + ($results | Where-Object { -not $_.ok }).Count + " failed of " + $results.Count
foreach ($s in $Scenarios) { Remove-Lab (Join-Path $Root ("hlab_" + $s)) }
Remove-Lab $refLab
