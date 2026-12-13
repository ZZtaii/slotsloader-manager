<#
  missing_refs_test.ps1: a broken or incomplete mod never gives an outfit the game cannot load. After the build, for every outfit
  and every option a player can pick, no file the game reads for it names a mesh, material file, texture, chain or .user file
  that neither the game nor the costume pak has. Offline, the normal mode (-Manager: Manager mode). Not shipped.

  Report 11/12 ("Yasmine Josie Rider Outfit", Nexus 3938): the character select froze on that outfit. Its slot's model parts file
  names parts 31 and 32, whose material files named three textures of the mod's "(REQUIRED) Textures" add-on, which the outfit
  did not wear; the slot check read the scene only (part 01, rebuilt) and never that file. The test's case is that archive
  WITHOUT that add-on (-Without "Yasmine Josie Rider Textures"): what a broken download or a missing option gives.

  A lab under -Root (default C:\t\missingrefs\) gets -Archive under reframework\costume_mods\<Fighter>\: as it is, or, with
  -Without, a copy without the archive's folder of that name (a .zip). A path outside -Root is refused before anything is written
  or deleted. The game folder is never written: its re_chunk_000.pak is -BasePak (read only, the loader's --base-pak), -LoaderData
  and -Dlc are read only. The checker, slot_refs.py (beside this file), reads the pak through -Paktool (python -I).

    powershell -File missing_refs_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Yasmine -Archive "<dir>\Yasmine Josie Rider Outfit 3938 1 ....zip" -Without "Yasmine Josie Rider Textures" `
        [-ExpectOutfits 2] [-Manager]

  Checks: the loader ran; every outfit's references resolve (its scene, the .user files of ours it names and theirs, the material
  files of ours they name), and so do the files and textures of every runtime option and base copy (slot_refs.py); an outfit left
  out is said in the log with its reason; -ExpectOutfits: at least that many outfits of the mod made.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string[]]$Archive,
  [string]$Without = "",
  [string]$Dlc = "",
  [string]$Root = "C:\t\missingrefs\",
  [int]$ExpectOutfits = 0,
  [switch]$Manager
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
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-60} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$mods = "$lab\reframework\costume_mods\$Fighter"
New-Item -ItemType Directory -Force $data, $mods, "$lab\reframework\plugins" | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
foreach ($a in $Archive) {
  if (-not $Without) { Copy-Item -LiteralPath $a $mods; continue }
  # the archive without its folder named -Without (the original is only read)
  $dst = Join-Path $mods ([IO.Path]::GetFileName($a)); Assert-Under $dst
  $src = [IO.Compression.ZipFile]::OpenRead($a)
  $out = [IO.Compression.ZipFile]::Open($dst, [IO.Compression.ZipArchiveMode]::Create)
  $left = 0
  try {
    foreach ($e in $src.Entries) {
      if ($e.FullName.StartsWith($Without.TrimEnd('/') + "/", [StringComparison]::OrdinalIgnoreCase)) { $left++; continue }
      $n = $out.CreateEntry($e.FullName); $w = $n.Open(); $r = $e.Open()
      try { $r.CopyTo($w) } finally { $r.Dispose(); $w.Dispose() }
    }
  } finally { $out.Dispose(); $src.Dispose() }
  Result "archive without `"$Without`"" ($left -gt 0) "$left entries left out of $([IO.Path]::GetFileName($a))"
}
if ($Manager) {   # a dummy plugin listed at its size and SHA-256 turns Manager mode on
  $plugin = "$lab\reframework\plugins\SF6_CostumeSlotsNative.dll"
  [IO.File]::WriteAllBytes($plugin, [Text.Encoding]::ASCII.GetBytes("missing_refs_test dummy plugin"))
  $sha = (Get-FileHash $plugin -Algorithm SHA256).Hash.ToLower()
  $json = '{"format": "sf6-manager-installs-1", "mods": [{"name": "Slots Loader", "enabled": true, "files": [' +
    '{"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": ' + (Get-Item $plugin).Length + ', "sha256": "' + $sha + '"}]}]}'
  [IO.File]::WriteAllText("$data\manager_installs.json", $json)
}

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
Copy-Item "$data\*.json" $runs -ErrorAction SilentlyContinue
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt")
Result $(if ($Manager) { "Manager mode" } else { "normal mode" }) (-not $Manager -xor [bool]($log -match "Manager mode: installed by the Slotsloader Manager"))

# Every reference of every outfit and option, read back from the pak
$pak = Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Select-Object -First 1
$checker = Join-Path $PSScriptRoot "slot_refs.py"
$opt = Join-Path $runs "costume_options.json"
$pyArgs = @("-I", $checker, $Paktool, $pak.FullName, $BasePak, $(if ($Dlc) { $Dlc } else { "-" }), (Join-Path $runs "outfits.json"))
if (Test-Path $opt) { $pyArgs += $opt }
$ErrorActionPreference = "Continue"
$refs = & python @pyArgs 2>&1 | ForEach-Object { "$_" }
$refsCode = $LASTEXITCODE
$ErrorActionPreference = "Stop"
$refs | Set-Content (Join-Path $runs "refs.txt")
$refs | Where-Object { $_ -match "^outfit |MISSING" } | Select-Object -First 30 | ForEach-Object { "    $_" }
Result "every reference of every outfit and option resolves" ($refsCode -eq 0) ("$($refs | Select-Object -Last 1)")

# What was left out is said, with its reason
$checked = $log | Where-Object { $_ -match "(\d+) slots checked, (\d+) left out" } | Select-Object -Last 1
$leftOut = if ("$checked" -match ", (\d+) left out") { [int]$Matches[1] } else { -1 }
$said = @($log | Where-Object { $_ -match "left out, the game could not load it: " })
Result "an outfit left out is said with its reason" ($leftOut -ge 0 -and $said.Count -eq $leftOut) ("$checked".Trim())
$said | ForEach-Object { "    $($_.Trim())" }
$notOffered = @($log | Where-Object { $_ -match "check: (runtime option .+ not offered|base copy of .+ dropped)" })
$notOffered | Select-Object -First 10 | ForEach-Object { "    $($_.Trim())" }

if ($ExpectOutfits -gt 0) {
  $made = @((Get-Content (Join-Path $runs "outfits.json") -Raw | ConvertFrom-Json).outfits | Where-Object { $_.source -like "$Fighter/*" })
  Result "outfits of the mod made" ($made.Count -ge $ExpectOutfits) "$($made.Count) (at least $ExpectOutfits)"
}

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
