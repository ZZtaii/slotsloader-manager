<#
  same_content_test.ps1: two extra outfits whose folders hold the same file names and sizes but other bytes (one texture
  recoloured) must each keep their own name and their own files. Offline, Manager mode (-Normal: the normal mode). Not shipped.

  The loader gives such folders one content id (identify_folder_mod: names and sizes); finalize_units then gives the second
  one (by path) an id of its own. Before the fix the first kept the name of the last folder scanned, so both outfits were
  named after the second folder (2026-12-07, Mai WT Swimwear 6 and 7: the game showed "Mai WT Swimwear 7" twice).
  The normal mode makes two outfits of such folders too (2026-12-08, Mai - High Priestess: "Same Content B" twice): the fix
  is in both modes.

  A lab under -Root (default C:\t\samecontent\) is made from -Mod (one or more folders holding natives\..., laid over each
  other in order: an outfit's files, e.g. a bundle's "01 Main files" then its body option), put twice under
  reframework\costume_mods\<Fighter>\ as "Same Content A" and "Same Content B"; in B the last 4 KB of its largest .tex of an outfit folder are
  inverted (same size). A dummy plugin and a manager_installs.json naming it turn Manager mode on (one outfit per folder);
  -Normal leaves both out.
  A path outside -Root is refused before anything is written or deleted. The game folder is never written: its
  re_chunk_000.pak is -BasePak (read only, the loader's --base-pak), -LoaderData and -Dlc are read only.

    powershell -File same_content_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Mai -Mod "<bundle>\01 Main files - X","<bundle>\02A Original - X"

  Checks: both folders scanned with one content id and told apart; Manager mode; two outfits in outfits.json, each named
  after its own folder (its modinfo name); in the pak, each slot's changed texture is its own folder's bytes.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string[]]$Mod,
  [string]$Dlc = "",
  [string]$Root = "C:\t\samecontent\",
  [switch]$Normal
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
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-52} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }
function Get-Sha([string]$f) { (Get-FileHash $f -Algorithm SHA256).Hash.ToLower() }

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$mods = "$lab\reframework\costume_mods\$Fighter"
New-Item -ItemType Directory -Force $data, $mods, "$lab\reframework\plugins" | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
$names = "Same Content A", "Same Content B"
foreach ($n in $names) {
  $d = Join-Path $mods $n
  foreach ($m in $Mod) { robocopy (Join-Path $m "natives") (Join-Path $d "natives") /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  [IO.File]::WriteAllText("$d\modinfo.ini", "name=$n`r`nversion=1`r`nauthor=test`r`n")
}
# B: the largest texture recoloured, same size
$tex = Get-ChildItem (Join-Path $mods $names[1]) -Recurse -File -Filter "*.tex.*" |
  Where-Object { $_.FullName -match '\\model\\esf\\esf\d{3}\\\d{3}\\' } | Sort-Object Length -Descending | Select-Object -First 1
if (-not $tex) { throw "no .tex file of an outfit folder (model\esf\esfNNN\NNN) in -Mod" }
$b = [IO.File]::ReadAllBytes($tex.FullName)
for ($i = [Math]::Max(0, $b.Length - 4096); $i -lt $b.Length; $i++) { $b[$i] = $b[$i] -bxor 0xFF }
[IO.File]::WriteAllBytes($tex.FullName, $b)
$texRel = $tex.FullName.Substring((Join-Path $mods $names[1]).Length + 1)
$texA = Join-Path (Join-Path $mods $names[0]) $texRel
$list = { param($n) Get-ChildItem (Join-Path $mods $n) -Recurse -File | Where-Object Name -ne "modinfo.ini" |
  ForEach-Object { $_.FullName.Substring((Join-Path $mods $n).Length) + "|" + $_.Length } | Sort-Object }
$same = -not (Compare-Object (& $list $names[0]) (& $list $names[1]))
Result "the two folders: same names and sizes" $same
Result "the two folders: the texture differs" ((Get-Sha $texA) -ne (Get-Sha $tex.FullName)) $tex.Name

# Manager mode: a dummy plugin listed at its size and SHA-256 (-Normal: none)
if (-not $Normal) {
  $plugin = "$lab\reframework\plugins\SF6_CostumeSlotsNative.dll"
  [IO.File]::WriteAllBytes($plugin, [Text.Encoding]::ASCII.GetBytes("same_content_test dummy plugin"))
  $json = '{"format": "sf6-manager-installs-1", "mods": [{"name": "Slots Loader", "enabled": true, "files": [' +
    '{"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": ' + (Get-Item $plugin).Length + ', "sha256": "' + (Get-Sha $plugin) + '"}]}]}'
  [IO.File]::WriteAllText("$data\manager_installs.json", $json)
}

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt") -Raw
Result $(if ($Normal) { "normal mode" } else { "Manager mode" }) ($Normal -xor ($log -match "Manager mode: installed by the Slotsloader Manager"))
Result "one content id, told apart" ($log -match [regex]::Escape("$Fighter/$($names[1]) (same files and sizes as $Fighter/$($names[0]))"))

$outfits = @((Get-Content "$data\outfits.json" -Raw | ConvertFrom-Json).outfits) |
  Where-Object { $_.source -like "$Fighter/Same Content *" }
Copy-Item "$data\outfits.json" (Join-Path $runs "outfits.json")
Result "two outfits" ($outfits.Count -eq 2) "$($outfits.Count)"
foreach ($n in $names) {
  $o = $outfits | Where-Object { $_.source -eq "$Fighter/$n" }
  Result "outfit of '$n' named after its folder" ($o -and $o.label -eq $n) $(if ($o) { "label '$($o.label)'" } else { "none" })
}

# Each slot's texture is its own folder's bytes
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1
$parts = ($texRel -replace '\\', '/') -split '/'
$registry = Get-Content "$data\registry.json" -Raw | ConvertFrom-Json
$fi = [Array]::IndexOf(($parts | ForEach-Object { $_.ToLower() }), "esf") + 2   # natives/stm/.../esf/esfNNN/<folder>/...
foreach ($n in $names) {
  $o = $outfits | Where-Object { $_.source -eq "$Fighter/$n" }
  if (-not $o -or -not $pak) { Result "slot of '$n' wears its own texture" $false "no outfit or no pak"; continue }
  $slot = $registry.slots | Where-Object { $_.fighter_dir -eq $o.fighter_dir -and $_.new_costume_no -eq $o.costume_no } | Select-Object -First 1
  # the slot's copy: its folder, and a file name that starts with "<esfNNN>_<folder>_" takes the slot's folder there too
  # (esf028_002_01_Body_NRRC.tex -> esf028_006_01_body_nrrc.tex); pak paths in lower case
  $p = $parts.Clone(); $own = $p[$fi]; $p[$fi] = $slot.new_folder
  $p[-1] = $p[-1] -replace ("^" + [regex]::Escape($p[$fi - 1] + "_" + $own + "_")), ($p[$fi - 1] + "_" + $slot.new_folder + "_")
  $outFile = Join-Path $runs ("slot_" + $p[$fi] + ".tex")
  & $Paktool extract $pak.FullName ($p -join '/').ToLower() $outFile | Out-Null
  $want = Get-Sha (Join-Path (Join-Path $mods $n) $texRel)
  $ok = (Test-Path $outFile) -and ((Get-Sha $outFile) -eq $want)
  Result "slot of '$n' wears its own texture" $ok ("folder " + $p[$fi])
}

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })