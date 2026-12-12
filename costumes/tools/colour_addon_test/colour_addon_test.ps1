<#
  colour_addon_test.ps1: a lone add-on of colour files only (esfFFF_CCC_cmd_NNN.user.2 of one game outfit, nothing else)
  must recolour that game outfit in a slot of its own: an outfit named after the mod, made from that game outfit, wearing
  the mod's colour files in place of the game's same-numbered ones and the game's other colours; an option of no outfit.
  Offline, the normal mode. Not shipped.

  Report 11/12 ("(C3) Akuma Devil Jin Color 01", Nexus 3620): esf022/003/esf022_003_cmd_001.user.2 alone. Made an option
  of the outfits whose files it replaces, then "changes nothing a model can swap (colour or other files only): not an
  option": the mod reached the game nowhere.

  A lab under -Root (default C:\t\colouraddon\) gets -Archive (one archive of colour files only) under
  reframework\costume_mods\<Fighter>\ (and -Others, more archives beside it). A path outside -Root is refused before anything
  is written or deleted. The game folder is never written: its re_chunk_000.pak is -BasePak (read only, the loader's
  --base-pak), -LoaderData and -Dlc are read only. A .zip is read by PowerShell, another archive by -SevenZip.

    powershell -File colour_addon_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Akuma -Archive "<dir>\(C3) Akuma Devil Jin Color 01 3620 1 2026-06-21T08-01Z iELGwoeby.7z"

  Checks: one outfit from the archive, made from the game outfit of its colour files' folder (registry original_folder);
  in its slot each colour number the archive ships is the mod's (the loader may bring a colour file made before a game
  update to the current type signatures: closer to the mod's bytes than to the game's), the game outfit's other colour
  files (000 to 010) the game's bytes; no option of costume_options.json is the archive's; no slot left out.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string]$Archive,
  [string[]]$Others = @(),
  [string]$Dlc = "",
  [string]$Root = "C:\t\colouraddon\",
  [string]$SevenZip = "C:\Program Files\7-Zip\7z.exe"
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
function Get-Diff([byte[]]$a, [byte[]]$b) {   # bytes that differ (a size difference counts whole)
  if ($a.Length -ne $b.Length) { return [Math]::Max($a.Length, $b.Length) }
  $n = 0; for ($i = 0; $i -lt $a.Length; $i++) { if ($a[$i] -ne $b[$i]) { $n++ } }; return $n
}

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs, $src | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$mods = "$lab\reframework\costume_mods\$Fighter"
New-Item -ItemType Directory -Force $data, $mods | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
foreach ($a in @($Archive) + $Others) { Copy-Item -LiteralPath $a -Destination $mods }

# The archive's colour files as read here (lower case pak path -> file)
if ($Archive -match '\.zip$') { Expand-Archive -LiteralPath $Archive -DestinationPath $src }
else { & $SevenZip x -y ("-o" + $src) $Archive | Out-Null }
$colour = '^natives/stm/product/model/esf/(esf\d{3})/(\d{3})/(esf\d{3}_\d{3}_cmd_(\d{3})\.user\.2)$'
$shipped = @{}; $other = 0; $where = @{}
Get-ChildItem $src -Recurse -File | Where-Object { $_.FullName -match '\\natives\\' } | ForEach-Object {
  $rel = ("natives" + $_.FullName.Substring($_.FullName.ToLower().IndexOf("\natives\") + 8)).Replace('\', '/').ToLower()
  if ($rel -match $colour) { $shipped[$Matches[4]] = $_.FullName; $where["$($Matches[1])/$($Matches[2])"] = $true } else { $other++ }
}
Result "the archive: colour files of one game outfit only" ($shipped.Count -gt 0 -and $other -eq 0 -and $where.Count -eq 1) `
  ("$($shipped.Count) colour files (" + (($shipped.Keys | Sort-Object) -join ", ") + "), $other other, of " + ($where.Keys -join ", "))
$fd, $folder = @($where.Keys)[0].Split('/')

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
foreach ($f in "outfits.json", "registry.json", "costume_options.json") { Copy-Item "$data\$f" (Join-Path $runs $f) -ErrorAction SilentlyContinue }
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt") -Raw
$m = [regex]::Match($log, "(\d+) slots checked, (\d+) left out")
Result "slot check: no slot left out" ($m.Success -and $m.Groups[2].Value -eq "0") $m.Value

$archiveName = Split-Path $Archive -Leaf
$outfits = @()
if (Test-Path "$data\outfits.json") {
  $outfits = @(@((Get-Content "$data\outfits.json" -Raw | ConvertFrom-Json).outfits) | Where-Object { $_.source -eq "$Fighter/$archiveName" })
}
$registry = if (Test-Path "$data\registry.json") { Get-Content "$data\registry.json" -Raw | ConvertFrom-Json } else { $null }
$slot = $null
if ($outfits.Count -eq 1) {
  $slot = $registry.slots | Where-Object { $_.fighter_dir -eq $outfits[0].fighter_dir -and $_.new_costume_no -eq $outfits[0].costume_no } | Select-Object -First 1
}
Result "one outfit from the archive, made from its game outfit" ($outfits.Count -eq 1 -and $slot -and $slot.original_folder -eq $folder -and $slot.fighter_dir -eq $fd) `
  ("outfits " + $outfits.Count + $(if ($slot) { ", $($slot.fighter_dir)/$($slot.original_folder) -> folder $($slot.new_folder)" } else { "" }) + "; wanted $fd/$folder")

# The slot's colour files: the mod's where it ships one, the game's elsewhere
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
if ($slot -and $pak) {
  $bad = @(); $mine = 0; $game = 0
  foreach ($k in 0..10) {
    $n = "{0:D3}" -f $k
    $gp = "natives/stm/product/model/esf/$fd/$folder/${fd}_${folder}_cmd_$n.user.2"
    $go = Join-Path $runs "game_$n"
    & $Paktool extract $BasePak $gp $go | Out-Null
    $so = Join-Path $runs "slot_$n"
    foreach ($name in "${fd}_${folder}_cmd_$n.user.2", "${fd}_$($slot.new_folder)_cmd_$n.user.2") {
      if (Test-Path $so) { break }
      & $Paktool extract $pak.FullName "natives/stm/product/model/esf/$fd/$($slot.new_folder)/$name" $so | Out-Null
    }
    if (-not (Test-Path $go)) { if ($shipped.ContainsKey($n) -and -not (Test-Path $so)) { $bad += "$n missing" }; continue }
    if (-not (Test-Path $so)) { $bad += "$n missing"; continue }
    $s = [IO.File]::ReadAllBytes($so); $g = [IO.File]::ReadAllBytes($go)
    if ($shipped.ContainsKey($n)) {
      $md = [IO.File]::ReadAllBytes($shipped[$n])
      if ((Get-Diff $s $md) -lt (Get-Diff $s $g)) { $mine++ } else { $bad += "$n the game's" }
    } elseif ((Get-Diff $s $g) -eq 0) { $game++ } else { $bad += "$n not the game's" }
  }
  Result "slot colours: the mod's numbers the mod's, the others the game's" ($bad.Count -eq 0 -and $mine -eq $shipped.Count) `
    ("mod's $mine, game's $game" + $(if ($bad.Count) { "; " + ($bad -join ", ") } else { "" }))
} else {
  Result "slot colours: the mod's numbers the mod's, the others the game's" $false "no slot or no pak"
}

# An option of no outfit: no option of the manifest from the archive (its folder), no "an option of the outfits" line
$asOption = @()
if (Test-Path "$data\costume_options.json") {
  $manifest = Get-Content "$data\costume_options.json" -Raw | ConvertFrom-Json
  foreach ($md in $manifest.mods) {
    foreach ($g in $md.groups) { foreach ($op in $g.options) { if ($op.folder -eq $archiveName) { $asOption += "$($md.key): $($op.name)" } } }
  }
}
$line = $log -match ("add-on [^\n]*" + [regex]::Escape($archiveName) + "[^\n]*an option of the outfits")
Result "an option of no outfit" ($asOption.Count -eq 0 -and -not $line) ((@($asOption) + $(if ($line) { "log: an option of the outfits" } else { @() })) -join "; ")

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
