<#
  stream_only_test.ps1: an extra outfit must wear the textures its mod ships only in their high-resolution form
  (natives\stm\streaming\...: no low-resolution file of its own at that path). Offline, normal mode. Not shipped.

  A replacement install pairs the game's low-resolution file of such a path with the mod's high-resolution one. An extra
  outfit made from that mod left them out: its material files kept naming the original path, where the pak has the game's
  pair, so the outfit wore the game's texture (2026-12-11, Akuma "Classic Akuma 3rd Strike Restoration for C2": its body
  colour mask esf022_000_01_Body_1_CMASK ships only in streaming\; the mod's colours fell on the game's mask, Colour 01
  showed pale white limbs).

  A lab under -Root (default C:\t\streamonly\) gets one outfit made from the game's own files of -FighterDir / -Folder
  (its body mesh and material file, part 01), plus the high-resolution file only of two textures that material names,
  their last 4 KB inverted (same size): one of the outfit's folder, one of the shared 000\ folder.
  A path outside -Root is refused before anything is written or deleted. The game folder is never written: its
  re_chunk_000.pak is -BasePak (read only, the loader's --base-pak), -LoaderData and -Dlc are read only.

    powershell -File stream_only_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc

  Checks: the outfit is built; the slot's material file names the slot's own path for both textures (and still the
  game's path for a texture the mod does not ship); at that path the pak holds the game's low-resolution file and the
  mod's high-resolution one.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [string]$Dlc = "",
  [string]$Fighter = "Akuma",
  [string]$FighterDir = "esf022",
  [string]$Folder = "002",
  [string]$Root = "C:\t\streamonly\"
)
$ErrorActionPreference = "Stop"
Push-Location $env:SystemRoot   # cmd (mklink, rmdir) refuses a UNC current folder
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
$lab = Join-Path $Root "lab"; $runs = Join-Path $Root "runs"
Assert-Under $lab; Assert-Under $runs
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
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-62} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }
function Get-Sha([string]$f) { (Get-FileHash $f -Algorithm SHA256).Hash.ToLower() }
# the UTF-16 strings of a file (6 characters or more)
function Get-Refs([string]$f) {
  $b = [IO.File]::ReadAllBytes($f); $out = @(); $s = ""
  for ($i = 0; $i + 1 -lt $b.Length; $i += 2) {
    if ($b[$i + 1] -eq 0 -and $b[$i] -ge 0x20 -and $b[$i] -lt 0x7f) { $s += [char]$b[$i] }
    else { if ($s.Length -ge 6) { $out += $s }; $s = "" }
  }
  $out
}
function Extract([string]$pak, [string]$path, [string]$out) {
  if (Test-Path $out) { Remove-Item $out }
  $ErrorActionPreference = "Continue"   # "hash not found" on stderr is an answer here
  & $Paktool extract $pak $path.ToLower() $out 2>&1 | Out-Null
  Test-Path $out
}

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$name = "Stream Only Test"
$dir = "$lab\reframework\costume_mods\$Fighter\$name"
New-Item -ItemType Directory -Force $data, $dir | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
[IO.File]::WriteAllText("$dir\modinfo.ini", "name=$name`r`nversion=1`r`nauthor=test`r`n")

# The outfit: the game's body mesh and material file of the folder
$model = "natives/stm/product/model/esf/$FighterDir"
$mesh = "$model/$Folder/01/${FighterDir}_${Folder}_01.mesh.230110883"
$mdf = "$model/$Folder/01/${FighterDir}_${Folder}_01_v00.mdf2.31"
foreach ($p in $mesh, $mdf) {
  $out = Join-Path $dir ($p -replace '/', '\')
  New-Item -ItemType Directory -Force (Split-Path $out) | Out-Null
  if (-not (Extract $BasePak $p $out)) { throw "not in the base pak: $p" }
}
# Two textures that material names, with a high-resolution twin in the game: one of the outfit's folder, one of 000/.
# The mod ships the twin only, changed.
$refs = @(Get-Refs (Join-Path $dir ($mdf -replace '/', '\')) | Where-Object { $_ -match '\.tex$' } | Sort-Object -Unique)
$picked = @{}
foreach ($r in $refs) {
  $low = $r.ToLower()
  foreach ($f in $Folder, "000") {
    if ($picked[$f] -or -not $low.StartsWith("product/model/esf/$FighterDir/$f/")) { continue }
    $stream = "natives/stm/streaming/$low.241101895"
    $out = Join-Path $dir ($stream -replace '/', '\')
    New-Item -ItemType Directory -Force (Split-Path $out) | Out-Null
    if (-not (Extract $BasePak $stream $out)) { continue }
    $b = [IO.File]::ReadAllBytes($out)
    for ($i = [Math]::Max(0, $b.Length - 4096); $i -lt $b.Length; $i++) { $b[$i] = $b[$i] -bxor 0xFF }
    [IO.File]::WriteAllBytes($out, $b)
    $picked[$f] = $low
  }
}
Result "texture of the outfit's folder shipped high-resolution only" ([bool]$picked[$Folder]) "$($picked[$Folder])"
Result "texture of 000/ shipped high-resolution only" ([bool]$picked["000"]) "$($picked['000'])"
# a texture of the outfit's folder the mod does not ship: the slot's material keeps the game's path for it
$untouched = $refs | Where-Object { $_.ToLower().StartsWith("product/model/esf/$FighterDir/$Folder/") -and $_.ToLower() -ne $picked[$Folder] } |
  Select-Object -First 1

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
Result "loader ran" ($code -eq 0) "exit $code"

$registry = Get-Content "$data\registry.json" -Raw | ConvertFrom-Json
$slot = @($registry.slots | Where-Object { $_.fighter_dir -eq $FighterDir -and $_.original_folder -eq $Folder }) | Select-Object -First 1
Result "outfit built" ([bool]$slot) $(if ($slot) { "folder $($slot.new_folder)" } else { "no slot" })
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
if ($slot -and $pak) {
  $nf = $slot.new_folder
  $slotMdf = Join-Path $runs "slot.mdf2"
  $have = Extract $pak.FullName ($mdf -replace "/$Folder/01/${FighterDir}_${Folder}_", "/$nf/01/${FighterDir}_${nf}_") $slotMdf
  Result "slot's material file in the pak" $have
  $slotRefs = if ($have) { @(Get-Refs $slotMdf | ForEach-Object { $_.ToLower() }) } else { @() }
  foreach ($f in $Folder, "000") {
    if (-not $picked[$f]) { continue }
    $ref = $picked[$f]
    # the slot's copy: its folder, and a file name that starts with "<esfNNN>_<folder>_" takes the slot's folder there too
    $leaf = $ref.Substring($ref.LastIndexOf('/') + 1) -replace ("^" + [regex]::Escape("${FighterDir}_${f}_")), "${FighterDir}_${nf}_"
    $own = $ref.Substring(0, $ref.LastIndexOf('/') + 1).Replace("/$FighterDir/$f/", "/$FighterDir/$nf/") + $leaf
    Result "material names the slot's $leaf" ($slotRefs -contains $own) $(if ($slotRefs -contains $ref) { "still $ref" } else { "" })
    $low = Join-Path $runs "low_$f.tex"; $high = Join-Path $runs "high_$f.tex"; $game = Join-Path $runs "game_$f.tex"
    $okLow = (Extract $pak.FullName "natives/stm/$own.241101895" $low) -and (Extract $BasePak "natives/stm/$ref.241101895" $game) -and
      ((Get-Sha $low) -eq (Get-Sha $game))
    Result "  low-resolution file at the slot's path: the game's" $okLow
    $modHigh = Join-Path $dir ("natives/stm/streaming/$ref.241101895" -replace '/', '\')
    $okHigh = (Extract $pak.FullName "natives/stm/streaming/$own.241101895" $high) -and ((Get-Sha $high) -eq (Get-Sha $modHigh))
    Result "  high-resolution file at the slot's path: the mod's" $okHigh
  }
  if ($untouched) { Result "a texture the mod does not ship keeps the game's path" ($slotRefs -contains $untouched.ToLower()) $untouched.ToLower() }
}

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
