<#
  shared_files_test.ps1: a modular mod (Fluffy options) whose outfit options need the files of one more option beside them
  (the material file, textures, colour and chain files: "!!Ibuki Shared Files(required)", "(REQUIRED) Textures") must wear
  them: always, in every outfit it makes, not as an option left off. Offline, the normal mode (-Manager: Manager mode, one
  outfit per variant). Not shipped.

  Report 11/12 ("Yasmine C1 Ibuki", Nexus 4267): the loader read that option as one more choice beside the outfits; the outfit
  wore the mod's body mesh over the game's material file (its materials defined nowhere: the dark checkerboard in game), and
  "Yasmine Josie Rider Outfit" (Nexus 3938) lost its body (textures missing: the part rebuilt from the game's).

  A lab under -Root (default C:\t\sharedfiles\) gets -Archive (one or more mod archives, each such a mod) under
  reframework\costume_mods\<Fighter>\. A path outside -Root is refused before anything is written or deleted. The game folder
  is never written: its re_chunk_000.pak is -BasePak (read only, the loader's --base-pak), -LoaderData and -Dlc are read only.

    powershell -File shared_files_test.ps1 -Exe build\costume_loader.exe -Paktool build\paktool.exe `
        -BasePak <game>\re_chunk_000.pak -LoaderData <game>\reframework\data\SF6_Costumes_Data\loader -Dlc <game>\dlc `
        -Fighter Yasmine -Archive "<dir>\YasC1bukii 4267 2 ....zip","<dir>\Yasmine Josie Rider Outfit 3938 1 ....zip" [-Manager]

  Checks: the loader names, for each archive, the option its outfits need ("<option> brings ...: the outfit's main files");
  the slot check finds no part whose materials no material file defines and no texture missing, and leaves no slot out;
  normal mode: that option is "base" in costume_options.json, among its slot's defaults and never offered as a choice;
  in the pak, every slot of the mod holds every file of that option (its model folder's files moved to the slot's folder,
  the others at their path).
#>
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Paktool,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$LoaderData,
  [Parameter(Mandatory)][string]$Fighter,
  [Parameter(Mandatory)][string[]]$Archive,
  [string]$Dlc = "",
  [string]$Root = "C:\t\sharedfiles\",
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
foreach ($a in $Archive) { Copy-Item -LiteralPath $a $mods }
if ($Manager) {   # a dummy plugin listed at its size and SHA-256 turns Manager mode on
  $plugin = "$lab\reframework\plugins\SF6_CostumeSlotsNative.dll"
  [IO.File]::WriteAllBytes($plugin, [Text.Encoding]::ASCII.GetBytes("shared_files_test dummy plugin"))
  $sha = (Get-FileHash $plugin -Algorithm SHA256).Hash.ToLower()
  $json = '{"format": "sf6-manager-installs-1", "mods": [{"name": "Slots Loader", "enabled": true, "files": [' +
    '{"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": ' + (Get-Item $plugin).Length + ', "sha256": "' + $sha + '"}]}]}'
  [IO.File]::WriteAllText("$data\manager_installs.json", $json)
}

& $Exe $lab --base-pak $BasePak > (Join-Path $runs "out.txt")
$code = $LASTEXITCODE
Copy-Item "$lab\SF6_CostumeLoader.log" (Join-Path $runs "log.txt") -ErrorAction SilentlyContinue
Result "loader ran" ($code -eq 0) "exit $code"
$log = Get-Content (Join-Path $runs "log.txt")
Result $(if ($Manager) { "Manager mode" } else { "normal mode" }) (-not $Manager -xor [bool]($log -match "Manager mode: installed by the Slotsloader Manager"))

# The options the outfits need, as the loader names them
$named = @($log | ForEach-Object { if ($_ -match "^\s*(?:\[[^\]]*\]\s*)?(.+?) brings (.+): the outfit's main files, always worn") { $Matches[1] } } | Select-Object -Unique)
Result "an option the outfits need, named for each archive" ($named.Count -ge $Archive.Count) ($named -join " / ")

# The slot check: no part without its materials, no texture missing, no slot left out
$noMat = @($log | Where-Object { $_ -match "defined by no material file of the outfit" })
$noTex = @($log | Where-Object { $_ -match "\(texture missing: " })
$checked = $log | Where-Object { $_ -match "(\d+) slots checked, (\d+) left out" } | Select-Object -Last 1
Result "slot check: every material of the mod's meshes defined" ($noMat.Count -eq 0) "$($noMat.Count) part(s) flagged"
Result "slot check: no texture missing" ($noTex.Count -eq 0) "$($noTex.Count) part(s) flagged"
Result "slot check: no slot left out" ([bool]($checked -match ", 0 left out")) ("$checked".Trim())

# Per archive: its cache folder (the archive's name, characters other than A-Z a-z 0-9 . - made "_", cut at 24, then
# "_<id>"), the options there the loader named (their modinfo.ini), the outfits made from it
$cache = "$lab\reframework\costume_mods\.cache"
$registry = Get-Content "$data\registry.json" -Raw | ConvertFrom-Json
$outfits = @((Get-Content "$data\outfits.json" -Raw | ConvertFrom-Json).outfits)
$options = if (-not $Manager -and (Test-Path "$data\costume_options.json")) { Get-Content "$data\costume_options.json" -Raw | ConvertFrom-Json } else { $null }
$pak = (Get-ChildItem $lab -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1).FullName
foreach ($a in $Archive) {
  $leaf = Split-Path $a -Leaf
  $key = $leaf -replace '[^A-Za-z0-9.\-]', '_'
  $key = $key.Substring(0, [Math]::Min(24, $key.Length)) + "_"
  $dirs = @(Get-ChildItem $cache -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name.StartsWith($key) })
  $mod = @($outfits | Where-Object { $_.source -like "$Fighter/$leaf*" })
  Result "'$leaf': outfits made" ($mod.Count -gt 0) "$($mod.Count)"
  $here = @(foreach ($d in $dirs) { Get-ChildItem $d.FullName -Recurse -File -Filter modinfo.ini |
    ForEach-Object { $i = $_; $n = $named | Where-Object { (Get-Content -LiteralPath $i.FullName) -contains "name=$_" } | Select-Object -First 1
                     if ($n) { [pscustomobject]@{ name = $n; dir = $i.DirectoryName } } } })
  Result "'$leaf': an option its outfits need" ($here.Count -gt 0) (($here | ForEach-Object { $_.name }) -join " / ")
 foreach ($h in $here) {
  $n = $h.name; $dir = $h.dir
  $files = @(Get-ChildItem -LiteralPath (Join-Path $dir "natives") -Recurse -File | ForEach-Object {
    ("natives" + $_.FullName.Substring((Join-Path $dir "natives").Length)).Replace('\', '/').ToLower() })
  if ($options) {
    $entry = @($options.mods | ForEach-Object { $m = $_; $_.groups | ForEach-Object { $_.options } | Where-Object { $_.name -eq $n } | ForEach-Object { [pscustomobject]@{ mod = $m; op = $_ } } })
    $base = $entry | Where-Object { $_.op.mode -eq "base" } | Select-Object -First 1
    # (an outfit with no option left to choose has no menu: not listed, nothing offered)
    Result "'$n': base option (worn, not a choice)" ([bool]$base -or $entry.Count -eq 0) $(if ($entry) { ($entry | ForEach-Object { $_.op.mode }) -join "," } else { "no menu for its outfit" })
    if ($base) {
      $slots = @($options.slots | Where-Object { $_.mod -eq $base.mod.key })
      $inDefaults = $slots.Count -gt 0 -and -not ($slots | Where-Object { $_.defaults -notcontains $base.op.id })
      $offered = $slots | Where-Object { $_.options.PSObject.Properties.Name -contains $base.op.id }
      Result "'$n': in its slot's defaults, never offered" ($inDefaults -and -not $offered) "$($slots.Count) slot(s)"
    }
  }
  # every slot of the mod holds every file of the option: a file of the original outfit's folder at the slot's folder (a name
  # that starts with "<esfNNN>_<folder>_" takes the slot's folder there too, except the chains: either name), any other file
  # at its own path
  foreach ($o in $mod) {
    $slot = $registry.slots | Where-Object { $_.fighter_dir -eq $o.fighter_dir -and $_.new_costume_no -eq $o.costume_no } | Select-Object -First 1
    if (-not $slot) { Result "'$n' in slot $($o.costume_no)" $false "no slot"; continue }
    $missing = @()
    foreach ($f in $files) {
      $cand = @($f)
      $pfx = "natives/stm/product/model/esf/$($slot.fighter_dir)/$($slot.original_folder)/"
      if ($f.StartsWith($pfx)) {
        $rest = $f.Substring($pfx.Length)
        $to = "natives/stm/product/model/esf/$($slot.fighter_dir)/$($slot.new_folder)/"
        $renamed = $rest -replace ("(^|/)" + [regex]::Escape("$($slot.fighter_dir)_$($slot.original_folder)_")), ("`$1$($slot.fighter_dir)_$($slot.new_folder)_")
        $cand = @(($to + $renamed), ($to + $rest))
      }
      $found = $false
      foreach ($p in $cand) {
        $out = Join-Path $runs "x.bin"
        if (Test-Path $out) { Remove-Item $out }
        # (a path not in the pak: paktool says so on stderr, which Stop would turn into an error)
        $ErrorActionPreference = "Continue"
        if ($pak) { & $Paktool extract $pak $p $out 2>$null | Out-Null }
        $ErrorActionPreference = "Stop"
        if (Test-Path $out) { $found = $true; break }
      }
      if (-not $found) { $missing += $cand[0] }
    }
    Result "'$n': its $($files.Count) files in slot $($slot.fighter_dir)/$($slot.new_folder)" ($missing.Count -eq 0) $(if ($missing) { "missing: " + ($missing[0..([Math]::Min(1, $missing.Count - 1))] -join ", ") } else { "" })
  }
 }
}

$fail = @($results | Where-Object { -not $_.ok }).Count
"`n{0} checks, {1} failed (runs in {2})" -f $results.Count, $fail, $runs
Remove-Lab
Pop-Location
exit $(if ($fail) { 1 } else { 0 })
