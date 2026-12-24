<#
  main_textures_test.ps1: a mod whose outfits ship their body mesh alone and whose textures are an option of their own
  ("A.K.I. 2B Bundle", Nexus 2027: "No Skirt", "01 Skirt", "00 Main Textures") must make outfits wearing those textures, with
  no On / Off row for them (docs/RUNTIME_OPTIONS.md, Main textures), and labels that say something ("No Skirt" / "Skirt", not
  "No" / "01"). With -Hair (Nexus 4420, "AKI with Emily Hair"): its hair is an option of the mod's outfit and of the game's
  five, its mesh, material file and chain one part unit (docs, Add-ons on other outfits). Offline, not shipped.

    powershell -File main_textures_test.ps1 -Exe build\costume_loader.exe -BasePak <game>\re_chunk_000.pak `
        -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc -Archive "<dir>\A.K.I. 2B Bundle....rar" `
        -Hair "<dir>\AKI Emily Hair Re9 - AIO ....zip"

  A lab under -Root (default C:\t\maintextures\); the game folder is only read.
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Archive,
  [string]$Hair = "",
  [string]$Dlc = "",
  [string]$Root = "C:\t\maintextures\"
)
$ErrorActionPreference = "Stop"
$lab = Join-Path $Root "lab"
if (-not $lab.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $lab.Contains("..") -or $Root.Length -lt 6) { throw "refused: $lab" }
if (Test-Path "$lab\dlc") { cmd /c rmdir ('"' + "$lab\dlc" + '"'); if (Test-Path "$lab\dlc") { throw "the link $lab\dlc could not be removed" } }
if (Test-Path $lab) { Remove-Item -LiteralPath $lab -Recurse -Force }
$data = "$lab\reframework\data\SF6_Costumes_Data"; $mods = "$lab\reframework\costume_mods\A.K.I"
New-Item -ItemType Directory -Force $data, $mods | Out-Null
robocopy $LoaderData "$data\loader" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if ($Dlc) { cmd /c mklink /J ('"' + "$lab\dlc" + '"') ('"' + $Dlc + '"') | Out-Null }
foreach ($a in @($Archive, $Hair) | Where-Object { $_ }) { Copy-Item -LiteralPath $a -Destination $mods }
$script:bad = 0
function Result([string]$name, [bool]$ok, [string]$detail = "") { if (-not $ok) { $script:bad++ }; "{0,-62} {1}  {2}" -f $name, $(if ($ok) { "PASS" } else { "FAIL" }), $detail }

& $Exe $lab --base-pak $BasePak > "$Root\out.txt"
Result "loader ran" ($LASTEXITCODE -eq 0)
$log = Get-Content "$lab\SF6_CostumeLoader.log" -Raw
Result "no slot left out" ($log -match "\d+ slots checked, 0 left out")
$o = Get-Content "$data\costume_options.json" -Raw -Encoding UTF8 | ConvertFrom-Json
$source = "A.K.I/" + (Split-Path $Archive -Leaf)
$mod = @($o.mods | Where-Object { $_.source -eq $source })
Result "one outfit for the archive" ($mod.Count -eq 1) "$($mod.Count)"
$options = @($mod.groups | ForEach-Object { $_.options })
Result "the main textures are no option" (-not ($options | Where-Object { $_.name -match "Texture" }))
$v = (@(($mod.groups | Where-Object { $_.name -eq "Version" }).options | ForEach-Object { $_.name }) -join " / ")
Result "the versions' names" ($v -eq "No Skirt / Skirt") $v
Result "the textures are the outfits' own" (([regex]::Matches($log, "which ships its mesh alone: part of the outfit, always worn")).Count -eq 2)
if ($Hair) {
  $worn = 0; $whole = $true
  foreach ($s in $o.slots) {
    foreach ($p in $s.options.PSObject.Properties) {
      $f = @($p.Value); $chain = @($f | Where-Object { $_.kind -eq "chain" })
      if (-not $chain) { continue }
      $worn++
      if (@($f | Where-Object { $_.kind -in "mesh", "material", "chain" -and $_.unit -ne $chain[0].target }).Count) { $whole = $false }
    }
  }
  Result "both hairs on the mod's outfit and the game's five" ($worn -eq 12) "$worn"
  Result "each hair is one part unit with its chain" $whole
}
if (Test-Path "$lab\dlc") { cmd /c rmdir ('"' + "$lab\dlc" + '"') }
if ($script:bad) { "$($script:bad) FAILED"; exit 1 } else { "all passed" }
