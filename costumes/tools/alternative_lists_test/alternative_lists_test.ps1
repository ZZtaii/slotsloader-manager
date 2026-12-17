<#
  alternative_lists_test.ps1: a modular mod (Fluffy options) with two option groups that are one choice (each option of
  either group replaces one same file, the body mesh) must give one outfit per option, not one per pairing; an option of
  such groups without a mesh (painted nails: colour files only) adds to the outfit picked and gets no outfit of its own.
  Groups whose options replace other files (an outfit, shoes of their own) still give one outfit per combination.
  Manager mode only (as "Install all variants" leaves an archive in costume_mods): the normal mode (an archive dropped
  by hand, no Manager) crosses the groups as before. Offline, both modes. Not shipped.

  Report 12/16 ("Ingrid C1 Bare Legs Bundle"): main files, then "02 C1 Shoes Variants" (02A-02F) and "03 Barefoot
  Variants" (03A-03F, 03G Painted Nails), every outfit option the body mesh esf032/001/01. The loader crossed the two
  groups: 36 outfits named "... - C2 Hair - Full - Barefoot - Hood - Full - C1 Shoes", the later group's mesh over the
  other's (a "C2 Hair" outfit showed the hood).

  The mods are made here (generated fixtures, small stand-in files: the combinations are made from the options' paths),
  never the user's mods. A lab under -Root (default C:\t\altlists\) gets them under reframework\costume_mods\Ryu\. A path
  outside -Root is refused before anything is written or deleted. The game folder is never written: its re_chunk_000.pak
  is -BasePak (read only, the loader's --base-pak), -LoaderData and -Dlc are read only.

    powershell -File alternative_lists_test.ps1 -Exe build\costume_loader.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader [-Dlc <game>\dlc]

  Checks, Manager mode (variants.json and the log): "Alt Lists Test" gives 6 variants, each named after exactly one
  outfit option and never after the nails; the log names the two groups as one list and the nails as no outfit; "Cross
  Test" (outfit x shoes, other files) gives 4 variants, each one outfit and one pair of shoes, no list named for it.
  Normal mode (the lab built again without the Manager): no list named, "Alt Lists Test" crossed as before (3 x 4 = 12
  combinations, the log's "modular mod ... 12 costumes"), "Cross Test" 4.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [string]$Dlc = "",
  [string]$Root = "C:\t\altlists\"
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression.FileSystem
Push-Location $env:SystemRoot   # cmd (mklink, rmdir) refuses a UNC current folder
$Exe = (Resolve-Path -LiteralPath $Exe).Path
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
$lab = Join-Path $Root "lab"; $runs = Join-Path $Root "runs"; $gen = Join-Path $runs "fixtures"
Assert-Under $lab; Assert-Under $runs; Assert-Under $gen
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
  $script:results += [pscustomobject]@{ ok = $ok }; "{0,-66} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }

Remove-Lab
if (Test-Path $runs) { Remove-Item $runs -Recurse -Force }
New-Item -ItemType Directory -Force $runs, $gen | Out-Null
$data = "$lab\reframework\data\SF6_Costumes_Data"
$mods = "$lab\reframework\costume_mods\Ryu"
function New-Lab([bool]$manager) {
  Remove-Lab
  New-Item -ItemType Directory -Force $data, $mods, "$lab\reframework\plugins" | Out-Null
  robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
  if (-not $manager) { return }
  # Manager mode: a dummy plugin listed at its size and SHA-256
  $plugin = "$lab\reframework\plugins\SF6_CostumeSlotsNative.dll"
  [IO.File]::WriteAllBytes($plugin, [Text.Encoding]::ASCII.GetBytes("alternative_lists_test dummy plugin"))
  $sha = (Get-FileHash $plugin -Algorithm SHA256).Hash.ToLower()
  [IO.File]::WriteAllText("$data\manager_installs.json", '{"format": "sf6-manager-installs-1", "mods": [{"name": "Slots Loader", "enabled": true, "files": [' +
    '{"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": ' + (Get-Item $plugin).Length + ', "sha256": "' + $sha + '"}]}]}')
}
New-Lab $true

# --- the fixtures: Ryu, Outfit 1 (esf001/001); part 01 the body, 02 another part ---
$esf = "natives/stm/product/model/esf/esf001/001"
function Add-Option([string]$mod, [string]$folder, [string[]]$ini, [string[]]$files) {
  $dir = Join-Path (Join-Path $gen $mod) "$mod\$folder"
  New-Item -ItemType Directory -Force $dir | Out-Null
  [IO.File]::WriteAllText((Join-Path $dir "modinfo.ini"), (($ini + "author=alternative_lists_test") -join "`r`n") + "`r`n")
  foreach ($f in $files) {
    $p = Join-Path $dir ($f -replace '/', '\')
    New-Item -ItemType Directory -Force (Split-Path $p) | Out-Null
    # stand-in bytes, different per option (the same bytes could be read as one outfit)
    [IO.File]::WriteAllBytes($p, [Text.Encoding]::ASCII.GetBytes("alternative_lists_test $mod/$folder/$f"))
  }
}
function Close-Mod([string]$mod) {
  $zip = Join-Path $gen "$mod.zip"
  [IO.Compression.ZipFile]::CreateFromDirectory((Join-Path $gen $mod), $zip)
}
$body = "$esf/01/esf001_001_01.mesh.230110883"
$bodyMdf = "$esf/01/esf001_001_01_v00.mdf2.31"
$part2 = "$esf/02/esf001_001_02.mesh.230110883"

# "Alt Lists Test": as the Ingrid bundle. Main files (a material file), "02 Shoes Variants" and "03 Barefoot Variants"
# (menu groups of the root), three outfits each, every one the body mesh; "03D Painted Nails" colour files only.
$A = "Alt Lists Test"
Add-Option $A "00 Menu" @("name=$A", "description=Enable Main files and choose one outfit.", "DummyMod=True") @()
Add-Option $A "01 Main files" @("name=Main files", "AddonFor=$A", "MenuPriority=3") @($bodyMdf)
Add-Option $A "02 Shoes Variants" @("name=Shoes Variants", "AddonFor=$A", "MenuPriority=2", "DummyMod=True") @()
Add-Option $A "03 Barefoot Variants" @("name=Barefoot Variants", "AddonFor=$A", "MenuPriority=1", "DummyMod=True") @()
$altNames = @()
foreach ($o in @(@("02A", "Hood - Shoes"), @("02B", "Cape - Shoes"), @("02C", "Hair - Shoes"))) {
  Add-Option $A "$($o[0]) $($o[1])" @("name=$($o[1])", "AddonFor=Shoes Variants", "Requirement=Main files") @($body); $altNames += $o[1] }
foreach ($o in @(@("03A", "Hood - Barefoot"), @("03B", "Cape - Barefoot"), @("03C", "Hair - Barefoot"))) {
  Add-Option $A "$($o[0]) $($o[1])" @("name=$($o[1])", "AddonFor=Barefoot Variants", "Requirement=Main files") @($body); $altNames += $o[1] }
Add-Option $A "03D Painted Nails" @("name=Painted Nails", "AddonFor=Barefoot Variants", "Requirement=Main files") `
  @("$esf/esf001_001_cmd_000.user.2", "$esf/esf001_001_cmd_001.user.2")
Close-Mod $A

# "Cross Test": outfits and shoes in files of their own (the body, part 02): every outfit with every pair of shoes
$B = "Cross Test"
Add-Option $B "00 Menu" @("name=$B", "DummyMod=True") @()
Add-Option $B "01 Main files" @("name=Main files", "AddonFor=$B") @($bodyMdf)
Add-Option $B "02 Outfit" @("name=Outfit", "AddonFor=$B", "DummyMod=True") @()
Add-Option $B "03 Shoes" @("name=Shoes", "AddonFor=$B", "DummyMod=True") @()
$outfitNames = @("Outfit Red", "Outfit Blue"); $shoeNames = @("Shoes Boots", "Shoes Heels")
Add-Option $B "02A Outfit Red" @("name=Outfit Red", "AddonFor=Outfit") @($body)
Add-Option $B "02B Outfit Blue" @("name=Outfit Blue", "AddonFor=Outfit") @($body)
Add-Option $B "03A Shoes Boots" @("name=Shoes Boots", "AddonFor=Shoes") @($part2)
Add-Option $B "03B Shoes Heels" @("name=Shoes Heels", "AddonFor=Shoes") @($part2)
Close-Mod $B

# --- the loader: one run per mode, the lab built anew for each ---
function Invoke-Loader([string]$tag) {
  foreach ($m in $A, $B) { Copy-Item -LiteralPath (Join-Path $gen "$m.zip") $mods }
  & $Exe $lab --base-pak $BasePak > (Join-Path $runs "$tag-out.txt")
  $code = $LASTEXITCODE
  Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "$tag-log.txt") -ErrorAction SilentlyContinue
  foreach ($f in "variants.json", "outfits.json", "registry.json") { Copy-Item "$data\$f" (Join-Path $runs "$tag-$f") -ErrorAction SilentlyContinue }
  Result "${tag}: loader ran" ($code -eq 0) "exit $code" | Write-Host   # (not part of the log returned)
  if (Test-Path (Join-Path $runs "$tag-log.txt")) { Get-Content (Join-Path $runs "$tag-log.txt") } else { @() }
}
"--- Manager mode ---"
$log = Invoke-Loader "manager"
Result "Manager mode" ([bool]($log -match "Manager mode: installed by the Slotsloader Manager"))
$variants = if (Test-Path "$data\variants.json") { (Get-Content "$data\variants.json" -Raw -Encoding UTF8 | ConvertFrom-Json).archives } else { @() }
function Labels([string]$mod) { @(@($variants | Where-Object { $_.source -eq "Ryu/$mod.zip" }) | ForEach-Object { $_.variants } | ForEach-Object { $_.label }) }
function Named([string]$label, [string[]]$names) {   # the option names a variant's label ends with, " - " separated
  @($names | Where-Object { $label.EndsWith(" - $_") -or $label.Contains(" - $_ - ") }) }

# Alt Lists Test: one outfit per option of the two groups
$la = Labels $A
Result "'$A': one variant per outfit option (6, not 3 x 4)" ($la.Count -eq 6) "$($la.Count) variant(s)"
$bad = @($la | Where-Object { (Named $_ $altNames).Count -ne 1 })
Result "'$A': each variant wears exactly one outfit option" ($la.Count -gt 0 -and $bad.Count -eq 0) $(if ($bad) { "e.g. " + $bad[0] } else { "" })
$covered = @($altNames | Where-Object { $n = $_; @($la | Where-Object { (Named $_ @($n)).Count -eq 1 }).Count -eq 1 })
Result "'$A': every outfit option has its variant" ($covered.Count -eq $altNames.Count) "$($covered.Count) of $($altNames.Count)"
$nails = @($la | Where-Object { $_ -match "Painted Nails" })
Result "'$A': the nails (no mesh) are no variant and in none" ($nails.Count -eq 0) $(if ($nails) { $nails[0] } else { "" })
$listLine = @($log | Where-Object { $_ -match "groups .*Shoes Variants.*: alternatives of one another" -or $_ -match "groups .*Barefoot Variants.*: alternatives of one another" })
Result "'$A': the log names the two groups one list" ($listLine.Count -ge 1) $(if ($listLine) { $listLine[0].Trim() } else { "" })
$nailLine = @($log | Where-Object { $_ -match "Painted Nails: no mesh, an add-on to the outfit picked" })
Result "'$A': the log says the nails are no outfit" ($nailLine.Count -ge 1)

# Cross Test: outfit x shoes, as before
$lb = Labels $B
Result "'$B': one variant per outfit and shoes (2 x 2)" ($lb.Count -eq 4) "$($lb.Count) variant(s)"
$badB = @($lb | Where-Object { (Named $_ $outfitNames).Count -ne 1 -or (Named $_ $shoeNames).Count -ne 1 })
Result "'$B': each variant one outfit and one pair of shoes" ($lb.Count -gt 0 -and $badB.Count -eq 0) $(if ($badB) { "e.g. " + $badB[0] } else { "" })
$crossList = @($log | Where-Object { $_ -match "groups .*(Outfit|Shoes)[^V]*: alternatives of one another" -and $_ -notmatch "Variants" })
Result "'$B': no list of alternatives named" ($crossList.Count -eq 0) $(if ($crossList) { $crossList[0].Trim() } else { "" })

# --- normal mode: the same archives, no Manager: crossed as 1.41.0 crosses them ---
"--- normal mode ---"
New-Lab $false
$log = Invoke-Loader "normal"
Result "normal mode (no Manager)" (-not [bool]($log -match "Manager mode: installed by the Slotsloader Manager"))
$lists = @($log | Where-Object { $_ -match "alternatives of one another" -or $_ -match "an add-on to the outfit picked" })
Result "normal: no list of alternatives, no add-on note" ($lists.Count -eq 0) $(if ($lists) { $lists[0].Trim() } else { "" })
function Costumes([string]$mod) {   # the log's "modular mod <mod's name or path>: N costumes"
  $l = @($log | Where-Object { $_ -match ("modular mod [^:]*" + [regex]::Escape($mod) + "[^:]*: (\d+) costumes?") }) | Select-Object -First 1
  if ($l -and $l -match ": (\d+) costumes?") { [int]$Matches[1] } else { -1 } }
$na = Costumes $A
Result "normal: '$A' crossed as before (3 x 4 = 12)" ($na -eq 12) "$na costume(s)"
$nb = Costumes $B
Result "normal: '$B' crossed (2 x 2 = 4)" ($nb -eq 4) "$nb costume(s)"

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
