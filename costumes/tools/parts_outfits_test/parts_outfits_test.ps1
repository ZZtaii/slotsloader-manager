<#
  parts_outfits_test.ps1: a modular mod (Fluffy options) whose options are the parts of outfits for several game outfits
  (bodies, heads and hair, each option made for one game outfit, none of them main files) must give an outfit for each game
  outfit an option is complete for, each wearing its parts, and every option of the mod must be reachable: worn by an
  outfit, or offered on one. Offline, the normal mode. Not shipped.

  Report 11/12 ("Akuma Heihachi Bundle", Nexus 3382): seven options hanging from the mod's root ("C1 - Face + Hair",
  "C1 - Outfit", "C2 - ...", "C3 - Face + Hair", "C3 - Mask", "C3 - Outfit"); the first by folder order, a head and hair,
  was the one outfit's first combination, no body mesh: the mod became an add-on, its bodies fitted no outfit's joints, and
  of the whole mod only "C1 Face/Hair" reached the game (an option of the game's Outfit 1). Alone, the mod gave no pak.

  A lab under -Root (default C:\t\partsoutfits\) gets -Archive (one mod archive, such a mod) under
  reframework\costume_mods\<Fighter>\ (and -Others, more archives beside it). A path outside -Root is refused before anything
  is written or deleted. The game folder is never written: its re_chunk_000.pak is -BasePak (read only, the loader's
  --base-pak), -LoaderData and -Dlc are read only. A .zip is read by PowerShell, another archive by -SevenZip.

    powershell -File parts_outfits_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Akuma -Archive "<dir>\Akuma Heihachi Bundle 3382 1 2026-08-05T02-01Z KgWqbptjA.zip" -Merged

  Checks: the loader does not call the mod an add-on; one outfit per game outfit an option of the archive ships a body mesh
  (part 01) for, made from that game outfit; each option is worn (each of its meshes in the slot made from its game outfit,
  the mod's bytes; a mesh of 000/NN in the slot's NN part) or offered (its id among a slot's options in
  costume_options.json); the slot check leaves no slot out.

  -Merged (report 11/12, Wael: "C1 / C2 / C3 together, it's redundant for us"): those outfits are versions of one outfit
  (the loader's version merge, docs/RUNTIME_OPTIONS.md, Versions): ONE outfit for the archive, made from the lowest of those
  game outfits; an option is then reachable too when its meshes' bytes are among the files of a slot's options or the slot's
  own (a version's), or when the version made for its game outfit is merged by its look (the loader's "(Outfit N): the look
  of" line: no option of its own, the base is worn). Without -Merged the versions must stay apart (other characters per
  outfit: Ingrid AoD, Mai Changli / Feixue / SuiSui).
  Run 8 (11/12): Heihachi's C3 / Mask swapped live in a fight crashed the game (a part with another number of materials).
  Such a version is kept apart (the loader's "never swapped in a fight" line) and so is its add-on ("-> an outfit of its
  own": C3 + Mask): -Merged counts them beside the one outfit, an option without a mesh (the mask) is worn when its files'
  bytes are in a slot made from its game outfit, and fight_swap_check.py (with -Python) must find no option mesh with another
  number of materials than the slot's.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string]$Archive,
  [string[]]$Others = @(),
  [switch]$Merged,
  [string]$Dlc = "",
  [string]$Root = "C:\t\partsoutfits\",
  [string]$SevenZip = "C:\Program Files\7-Zip\7z.exe",
  [string]$Python = "python"
)
$ErrorActionPreference = "Stop"
Push-Location $env:SystemRoot   # cmd (mklink, rmdir) refuses a UNC current folder
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
$lab = Join-Path $Root "lab"; $runs = Join-Path $Root "runs"; $src = Join-Path $runs "archive"
Assert-Under $lab; Assert-Under $runs; Assert-Under $src
function Remove-Lab {
  if (-not (Test-Path $lab)) { return }
  Get-ChildItem $lab -Force -Directory | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | ForEach-Object {
    Assert-Under $_.FullName; cmd /c rmdir ('"' + $_.FullName + '"')
    # a link still there would be followed by the recursive delete below, into the folder it points at (the game's, with -Dlc)
    if (Test-Path -LiteralPath $_.FullName) { throw "the link $($_.FullName) could not be removed: the lab is left as it is" } }
  Remove-Item $lab -Recurse -Force
}
$results = @()
function Result([string]$name, [bool]$ok, [string]$detail = "") {
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-60} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }
function Get-Sha([string]$f) { (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLower() }

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs, $src | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$mods = "$lab\reframework\costume_mods\$Fighter"
New-Item -ItemType Directory -Force $data, $mods | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
foreach ($a in @($Archive) + $Others) { Copy-Item -LiteralPath $a -Destination $mods }

# The archive's options as read here: each folder holding a natives folder, its model files (lower case, "/")
if ($Archive -match '\.zip$') { Expand-Archive -LiteralPath $Archive -DestinationPath $src }
else { & $SevenZip x -y ("-o" + $src) $Archive | Out-Null }
$options = @()
Get-ChildItem $src -Recurse -Directory -Filter natives | ForEach-Object {
  $dir = $_.Parent.FullName
  $name = $_.Parent.Name
  $files = @{}
  Get-ChildItem $_.FullName -Recurse -File | ForEach-Object {
    $rel = ("natives" + $_.FullName.Substring($dir.Length + 8)).Replace('\', '/').ToLower()
    $files[$rel] = $_.FullName
  }
  $options += [pscustomobject]@{ folder = $name; files = $files }
}
Result "options read from the archive" ($options.Count -gt 0) "$($options.Count)"
$model = '^natives/stm/product/model/esf/(esf\d{3})/(\d{3})/(\d{2})/([^/]+\.mesh\.\d+)$'
# the game outfits an option ships a body mesh (part 01) for: "<fd>/<folder>"
$want = @{}
foreach ($op in $options) { foreach ($p in $op.files.Keys) { if ($p -match $model -and $Matches[2] -ne "000" -and $Matches[3] -eq "01") { $want["$($Matches[1])/$($Matches[2])"] = $true } } }

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
foreach ($f in "outfits.json", "registry.json", "costume_options.json") { Copy-Item "$data\$f" (Join-Path $runs $f) -ErrorAction SilentlyContinue }
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt") -Raw
Result "the mod is not made an add-on" (-not ($log -match "modular mod .* gives? no costume")) ""
$m = [regex]::Match($log, "(\d+) slots checked, (\d+) left out")
Result "slot check: no slot left out" ($m.Success -and $m.Groups[2].Value -eq "0") $m.Value

$archiveName = Split-Path $Archive -Leaf
$outfits = @()
if (Test-Path "$data\outfits.json") {
  $outfits = @(@((Get-Content "$data\outfits.json" -Raw | ConvertFrom-Json).outfits) | Where-Object { $_.source -eq "$Fighter/$archiveName" })
}
$registry = if (Test-Path "$data\registry.json") { Get-Content "$data\registry.json" -Raw | ConvertFrom-Json } else { $null }
$slots = @()
foreach ($o in $outfits) {
  $s = $registry.slots | Where-Object { $_.fighter_dir -eq $o.fighter_dir -and $_.new_costume_no -eq $o.costume_no } | Select-Object -First 1
  if ($s) { $slots += $s }
}
$made = @($slots | ForEach-Object { "$($_.fighter_dir)/$($_.original_folder)" } | Sort-Object -Unique)
$expected = @($want.Keys | Sort-Object)
if ($Merged) {
  # kept apart for a fight: the versions refused ("not with ...: never swapped in a fight") and their add-ons made outfits
  $apart = [regex]::Matches($log, "versions of one archive: .* not with .*never swapped in a fight").Count
  $apart += [regex]::Matches($log, "versions of one archive: .* -> an outfit of its own ").Count
  $low = @($expected | Select-Object -First 1)
  $fromLow = @($slots | Where-Object { "$($_.fighter_dir)/$($_.original_folder)" -eq $low[0] })
  Result "versions merged: one outfit from the lowest game outfit (+ $apart kept apart for a fight)" `
    (($outfits.Count -eq 1 + $apart) -and $fromLow.Count -eq 1) `
    ("outfits " + $outfits.Count + " (" + ($outfits.label -join ", ") + "), made from " + ($made -join ", ") + "; wanted " + ($low -join ", "))
} else {
  Result "one outfit per game outfit an option is complete for" (($outfits.Count -eq $expected.Count) -and -not (Compare-Object $made $expected)) `
    ("outfits " + $outfits.Count + " (" + ($outfits.label -join ", ") + "), made from " + ($made -join ", ") + "; wanted " + ($expected -join ", "))
}
# (-Merged) the game outfits whose version is merged by its look: "<fd>/<folder>" (Outfit N's folder 00N)
$looks = @{}
foreach ($mm in [regex]::Matches($log, "\(Outfit (\d+)\): the look of ")) { $looks[("{0:D3}" -f [int]$mm.Groups[1].Value)] = $true }
# (-Merged) the bytes of the slots' option files and of the slot files they replace
$pakShas = @{}

# Worn: each mesh of the option in the slot made from its game outfit (000/NN: that of the option's other files), mod bytes
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
$manifest = if (Test-Path "$data\costume_options.json") { Get-Content "$data\costume_options.json" -Raw | ConvertFrom-Json } else { $null }
$n = 0
if ($Merged -and $manifest -and $pak) {
  $meshPaths = @{}
  foreach ($sl in $manifest.slots) {
    foreach ($id in @($sl.options.PSObject.Properties.Name)) {
      foreach ($e in @($sl.options.$id)) {
        if ($e.kind -eq "mesh") { $meshPaths[$e.path] = $true; $meshPaths[$e.target] = $true }
        # a part whose material file an option replaces: the slot's own mesh there
        if ($e.kind -eq "material" -and $e.target -match '_v00\.mdf2$') { $meshPaths[($e.target -replace '_v00\.mdf2$', '.mesh')] = $true }
      }
    }
  }
  foreach ($p in $meshPaths.Keys) {
    $out = Join-Path $runs ("pak_" + ($n++) + ".mesh")
    & $Paktool extract $pak.FullName ("natives/stm/" + $p + ".230110883") $out | Out-Null
    if (Test-Path $out) { $pakShas[(Get-Sha $out)] = $true }
  }
}
$file = '^natives/stm/product/model/esf/(esf\d{3})/(\d{3})/(\d{2})/([^/]+\.\d+)$'
foreach ($op in $options) {
  $own = @($op.files.Keys | Where-Object { $_ -match $model -and $Matches[2] -ne "000" } | ForEach-Object { $null = $_ -match $model; "$($Matches[1])/$($Matches[2])" } | Sort-Object -Unique)
  $meshes = @($op.files.Keys | Where-Object { $_ -match $model })
  # what tells it is worn: its meshes; without one (a texture: C3 Mask), its model files of one game outfit's folder
  $chk = $meshes
  if (-not $meshes.Count) {
    $own = @($op.files.Keys | Where-Object { $_ -match $file -and $Matches[2] -ne "000" } | ForEach-Object { $null = $_ -match $file; "$($Matches[1])/$($Matches[2])" } | Sort-Object -Unique)
    $chk = @($op.files.Keys | Where-Object { $_ -match $file -and $Matches[2] -ne "000" })
  }
  $worn = $false
  if ($chk.Count -gt 0 -and $pak -and $own.Count -eq 1) {
    $fd = $own[0].Split('/')[0]; $from = $own[0].Split('/')[1]
    # any slot made from that game outfit wearing all of them, the mod's bytes (a version kept apart and its add-on's
    # outfit are two slots of one game outfit)
    foreach ($s in @($slots | Where-Object { $_.fighter_dir -eq $fd -and $_.original_folder -eq $from })) {
      $all = $true
      foreach ($p in $chk) {
        $null = $p -match $file
        $f = $Matches[2]; $part = $Matches[3]; $name = $Matches[4]
        $name = $name -replace ("^" + $fd + "_" + $f + "_"), ($fd + "_" + $s.new_folder + "_")
        $target = "natives/stm/product/model/esf/$fd/$($s.new_folder)/$part/$name"
        $out = Join-Path $runs ("slot_" + ($n++) + ".bin")
        & $Paktool extract $pak.FullName $target $out | Out-Null
        if (-not (Test-Path $out) -or (Get-Sha $out) -ne (Get-Sha $op.files[$p])) { $all = $false; break }
      }
      if ($all) { $worn = $true; break }
    }
  }
  # Offered: its id (by its folder, in the mod entries of the manifest) among a slot's options
  $offered = $false
  if ($manifest) {
    foreach ($sl in $manifest.slots) {
      if ($sl.game) { continue }
      $mod = $manifest.mods | Where-Object { $_.key -eq $sl.mod } | Select-Object -First 1
      $ids = @($mod.groups | ForEach-Object { $_.options } | Where-Object { $_.folder -eq $op.folder } | ForEach-Object { $_.id })
      $there = @($sl.options.PSObject.Properties.Name)
      if ($ids | Where-Object { $there -contains $_ }) { $offered = $true }
    }
  }
  # (-Merged) in a version: its meshes' bytes among the slot's option files; or its version merged by its look
  $inVersion = $Merged -and $meshes.Count -gt 0 -and -not ($meshes | Where-Object { -not $pakShas.ContainsKey((Get-Sha $op.files[$_])) })
  $byLook = $Merged -and $own.Count -eq 1 -and $looks.ContainsKey($own[0].Split('/')[1])
  Result ("option '" + $op.folder + "' reachable") ($worn -or $offered -or $inVersion -or $byLook) `
    $(if ($worn) { "worn" } elseif ($offered) { "offered" } elseif ($inVersion) { "in a version" } elseif ($byLook) { "merged by its look" } else { "nowhere" })
}

# Fight-safe options (run 8): no option mesh with another number of materials than the slot's
$check = Join-Path $PSScriptRoot "..\fight_swap_check\fight_swap_check.py"
& $Python -I $check --game $lab --paktool $Paktool --base-pak $BasePak --work (Join-Path $runs "fight_meshes") > (Join-Path $runs "fight_check.txt")
$fc = $LASTEXITCODE
Result "fight swaps: no part changes its number of materials" ($fc -eq 0) `
  ("exit $fc, " + (Get-Content (Join-Path $runs "fight_check.txt") | Select-Object -Last 1))

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
