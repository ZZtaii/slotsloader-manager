<#
  extra_weapon_test.ps1: an extra outfit must show the game's own weapon (model parts) when a Replace original mod has
  replaced that weapon in the game folder. Offline, Manager mode. Not shipped.

  The costume scene names its weapon meshes only through battle_ud/<fd>vNN_model_parts.user. An extra outfit that ships
  no weapon kept the scene's reference to that game file, which names the game's weapon paths: the game read the
  replacement's loose files there (2026-12-09, "Mai - Diao Chan Feet - C2 Test 1" wore the weapon of "Mai - High
  Priestess", installed as Replace original on Mai Outfit 2).

  A lab under -Root (default C:\t\extraweapon\) gets -Mod (a folder holding natives\...) as an extra outfit of -Fighter,
  the files of -Replace (a folder holding natives\...) as loose files in the lab's natives folder, and their game paths
  read as turned off (SF6_COSTUME_TEST_TURNED_OFF), as the Manager's Replace original leaves them. -DropWeapon removes the
  mod's files of the weapon folders (<fd>/<folder>/3N/) first: an outfit that ships no weapon.
  A path outside -Root is refused before anything is written or deleted. The game folder is never written: its
  re_chunk_000.pak is -BasePak (read only), -LoaderData and -Dlc are read only.

    powershell -File extra_weapon_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Mai -Mod "<mod folder>" -Replace "<replacement folder>" [-DropWeapon] [-Follow]

  -GameNatives <copy of the game's natives folder>, in place of -Replace: the game as it is, its pak's rows turned off by
  the Manager's Replace original installs and their files in that folder (a copy: the lab links it, the game's is never
  linked). The base pak must be that game's.

  -Others "<folder>|<folder>": more extra outfits of -Fighter, copied in beside it.
  -Before <mod folder>: an earlier version of the outfit built first; the checks are on the next build over that pak.
  -GameRoot <game folder>: its manager_installs.json (and names, parts) and the plugin they name, copied in (read only).
  -SwapRepairs: swap_repairs.txt in the data folder (the Manager's swap repairs on).
  -Settings <settings.json>: the game's Slots Loader settings (reframework\data\SF6_CostumeSlots_data), copied in.
  -Stock <a natives folder of the game's own files> (REtool extract): what the checks compare with, for rows the base pak
  has turned off (with -GameNatives they cannot be read from it).

  -Follow sets SF6_COSTUME_TEST_FOLLOW_REPLACEMENTS=1 (the build as before the rule): the checks of the weapon must fail.
  Checks: the outfit is built; the slot's scene names a model parts file of the slot (battle<NNN>/); every weapon mesh
  and material that file names is the game's own bytes (the replacement's differ), read from the loader's pak.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string]$Mod,
  [string]$Replace = "",
  [string]$GameNatives = "",
  [string]$Stock = "",
  [string]$Others = "",
  [string]$Settings = "",
  [string]$Dlc = "",
  [string]$Root = "C:\t\extraweapon\",
  [switch]$DropWeapon,
  [switch]$SwapRepairs,
  [string]$GameRoot = "",
  [string]$Before = "",
  [switch]$Follow
)
$ErrorActionPreference = "Stop"
if (-not $Replace -and -not $GameNatives) { throw "give -Replace or -GameNatives" }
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
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-60} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }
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
$name = "Extra Weapon Test"
$dir = "$lab\reframework\costume_mods\$Fighter\$name"
New-Item -ItemType Directory -Force $data, $dir, "$lab\reframework\plugins" | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
robocopy (Join-Path $Mod "natives") "$dir\natives" /E /NFL /NDL /NJH /NJS /NP | Out-Null
[IO.File]::WriteAllText("$dir\modinfo.ini", "name=$name`r`nversion=1`r`nauthor=test`r`n")
# other outfits of the fighter beside it (copies), as the game folder has them
foreach ($o in @($Others -split '\|' | Where-Object { $_ })) { robocopy $o (Join-Path (Split-Path $dir) (Split-Path $o -Leaf)) /E /NFL /NDL /NJH /NJS /NP | Out-Null }
if ($DropWeapon) {
  $w = @(Get-ChildItem "$dir\natives" -Recurse -File | Where-Object { $_.FullName -match '\\model\\esf\\esf\d{3}\\\d{3}\\3\d\\' })
  $w | Remove-Item
  Result "mod's weapon files dropped" ($w.Count -gt 0) "$($w.Count)"
}
if ($GameNatives) {
  # The game's own state: its natives folder (a copy) linked in; its pak's rows are turned off already
  cmd /c mklink /J ('"' + "$lab\natives" + '"') ('"' + $GameNatives + '"') | Out-Null
  $repl = @()
  Result "game's natives folder linked" (Test-Path "$lab\natives\stm")
} else {
  # The replacement: loose files in the lab's natives folder, their game rows read as turned off
  robocopy (Join-Path $Replace "natives") "$lab\natives" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  $repl = @(Get-ChildItem "$lab\natives" -Recurse -File | ForEach-Object { ("natives" + $_.FullName.Substring("$lab\natives".Length)).Replace('\', '/').ToLower() })
  [IO.File]::WriteAllLines("$runs\turned_off.txt", $repl)
  Result "replacement files laid over the game" ($repl.Count -gt 0) "$($repl.Count)"
}

# Manager mode: a dummy plugin listed at its size and SHA-256
$plugin = "$lab\reframework\plugins\SF6_CostumeSlotsNative.dll"
[IO.File]::WriteAllBytes($plugin, [Text.Encoding]::ASCII.GetBytes("extra_weapon_test dummy plugin"))
$json = '{"format": "sf6-manager-installs-1", "mods": [{"name": "Slots Loader", "enabled": true, "files": [' +
  '{"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": ' + (Get-Item $plugin).Length + ', "sha256": "' + (Get-Sha $plugin) + '"}]}]}'
[IO.File]::WriteAllText("$data\manager_installs.json", $json)
if ($GameRoot) {   # the Manager's real install list and the plugin it names (copies)
  Copy-Item "$GameRoot\reframework\plugins\SF6_CostumeSlotsNative.dll" $plugin -Force
  foreach ($n in "manager_installs.json", "manager_names.json", "manager_parts.json") {
    $s = "$GameRoot\reframework\data\SF6_Costumes_Data\$n"; if (Test-Path $s) { Copy-Item $s "$data\$n" -Force } }
}
if ($SwapRepairs) { [IO.File]::WriteAllText("$data\swap_repairs.txt", "") }   # as the Manager turns them on
if ($Settings) {   # the game's reframework\data\SF6_CostumeSlots_data\settings.json (runtime options, outfit names)
  New-Item -ItemType Directory -Force "$lab\reframework\data\SF6_CostumeSlots_data" | Out-Null
  Copy-Item $Settings "$lab\reframework\data\SF6_CostumeSlots_data\settings.json"
}

if (-not $GameNatives) { $env:SF6_COSTUME_TEST_TURNED_OFF = "$runs\turned_off.txt" }
$env:SF6_COSTUME_TEST_OWN_DEBUG = "1"
if ($Follow) { $env:SF6_COSTUME_TEST_FOLLOW_REPLACEMENTS = "1" } else { Remove-Item Env:SF6_COSTUME_TEST_FOLLOW_REPLACEMENTS -ErrorAction SilentlyContinue }
if ($Before) {   # a build of an earlier version of the outfit first: the checked build is the next one, over that pak
  Remove-Item "$dir\natives" -Recurse -Force
  robocopy (Join-Path $Before "natives") "$dir\natives" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  & $Exe $lab --base-pak $BasePak > (Join-Path $runs "out_before.txt")
  Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log_before.txt") -ErrorAction SilentlyContinue
  Remove-Item "$lab\SF6_CostumeLoader.log" -ErrorAction SilentlyContinue
  Remove-Item "$dir\natives" -Recurse -Force
  robocopy (Join-Path $Mod "natives") "$dir\natives" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($DropWeapon) { Get-ChildItem "$dir\natives" -Recurse -File | Where-Object { $_.FullName -match '\\model\\esf\\esf\d{3}\\\d{3}\\3\d\\' } | Remove-Item }
  (Get-Item "$dir\modinfo.ini").LastWriteTime = Get-Date
}
& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Remove-Item Env:SF6_COSTUME_TEST_TURNED_OFF, Env:SF6_COSTUME_TEST_OWN_DEBUG -ErrorAction SilentlyContinue
Remove-Item Env:SF6_COSTUME_TEST_FOLLOW_REPLACEMENTS -ErrorAction SilentlyContinue
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt") -Raw
Result "Manager mode" ($log -match "Manager mode: installed by the Slotsloader Manager")
if (-not $GameNatives) { Result "the replacement's rows read as turned off" ($log -match "test: $($repl.Count) game files read as turned off") }
Result "turned-off rows all accounted for" (-not ($log -match "turned-off rows of the base pak have no file"))

$outfit = @((Get-Content "$data\outfits.json" -Raw | ConvertFrom-Json).outfits) | Where-Object { $_.source -eq "$Fighter/$name" } | Select-Object -First 1
$registry = Get-Content "$data\registry.json" -Raw | ConvertFrom-Json
$slot = if ($outfit) { $registry.slots | Where-Object { $_.fighter_dir -eq $outfit.fighter_dir -and $_.new_costume_no -eq $outfit.costume_no } | Select-Object -First 1 }
Result "outfit built" ([bool]$slot) $(if ($slot) { "$($slot.fighter_dir)/$($slot.new_folder) from $($slot.original_folder)" } else { "none" })
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
if (-not $slot -or -not $pak) { Remove-Lab; Pop-Location; exit 1 }
$fd = $slot.fighter_dir; $nf = $slot.new_folder

# the slot's scene and the model parts file it names
$sceneOut = Join-Path $runs "scene.scn.20"
$sceneName = ($registry.slots | Where-Object { $_.fighter_dir -eq $fd -and $_.new_folder -eq $nf } | Select-Object -First 1).scene_name
if (-not $sceneName) { $sceneName = "${fd}v" + ([int]$slot.new_costume_no).ToString("00") }
$haveScene = Extract $pak.FullName "natives/stm/product/charparam/esf/$fd/$sceneName.scn.20" $sceneOut
Result "slot's scene in the pak" $haveScene $sceneName
$mp = if ($haveScene) { Get-Refs $sceneOut | Where-Object { $_ -match '_model_parts\.user' } | Select-Object -First 1 }
$mpPath = if ($mp) { "natives/stm/" + $mp.TrimStart('@', ' ') + ".2" }
Result "scene names the slot's own model parts file" ([bool]($mp -and $mp -match "/battle$nf/")) "$mp"
$mpOut = Join-Path $runs "model_parts.user.2"
$haveMp = $mpPath -and ((Extract $pak.FullName $mpPath $mpOut) -or (Extract $BasePak $mpPath $mpOut))
if ($haveMp) {
  foreach ($r in (Get-Refs $mpOut | Where-Object { $_ -match '\.(mesh|mdf2)$' } | ForEach-Object { $_.TrimStart('@', ' ') } | Sort-Object -Unique)) {
    $ext = if ($r -match '\.mesh$') { "230110883" } else { "31" }
    $p = "natives/stm/$r.$ext"
    $got = Join-Path $runs "got.bin"
    $from = if (Extract $pak.FullName $p $got) { "slot" } else { $null }
    $loose = Join-Path $lab ($p.Replace('/', '\'))
    if (-not $from -and (Test-Path $loose)) { Copy-Item $loose $got; $from = "replacement (loose)" }
    if (-not $from -and (Extract $BasePak $p $got)) { $from = "game" }
    # the game's own bytes of the same part: the path with the original folder and stem
    $orig = ($p -replace "/$fd/$nf/", "/$fd/$($slot.original_folder)/") -replace "/${fd}_${nf}_", "/${fd}_$($slot.original_folder)_"
    $want = Join-Path $runs "want.bin"
    $stockFile = if ($Stock) { Join-Path $Stock ($orig.Substring("natives/".Length).Replace('/', '\')) }
    $haveWant = if ($stockFile -and (Test-Path $stockFile)) { Copy-Item $stockFile $want -Force; $true } else { Extract $BasePak $orig $want }
    $looseOrig = Join-Path $lab ($orig.Replace('/', '\'))
    if ((Test-Path $looseOrig) -and $from -and ((Get-Sha $got) -eq (Get-Sha $looseOrig))) { $from += ", the replacement's bytes" }
    $ok = $from -and $haveWant -and ((Get-Sha $got) -eq (Get-Sha $want))
    Result ("game's own " + ($r -split '/')[-1]) ([bool]$ok) "read from $from at $r"
  }
}

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
