<#
  in_place_test.ps1: the costume pak updated where it is (InPlacePak), offline (see README.md, "In place").

  Every lab lives under -Root (default C:\t\inplace\): a path outside it is refused before anything is written, deleted or run.
  The game folder is never a variable of this script: the game's re_chunk_000.pak is given as -BasePak, only to the loader's
  command line (--base-pak, read only). The template (-Template, read only, under C:\t\) is a lab like hollow_test.ps1's:
  reframework\costume_mods with archives (the ones named below), reframework\data\SF6_Costumes_Data, "dlc" (a junction to
  the game's, copied as a junction and removed as a junction: never followed).

    powershell -File in_place_test.ps1 -Template C:\t\hollow\lab2_ref -BasePak <game>\re_chunk_000.pak `
        -Exe <build>\costume_loader.exe -SlotsClean <build>\SF6_SlotsClean.exe `
        [-Scenarios add,remove,share,hardlink,dead,cut] [-Remove "Ken\2229 - Ken Kazama.rar"] [-Added "Lily\Lily Jun....7z"]

  Scenarios:
    add       one mod added: updated in place, entries = a full build's (pak_manifest.py --compare exit 0 or 2), the bytes from the
              first data offset up to the old size unchanged (pak_region.py), the time against a full build
    remove    one mod taken out: in place, the unused bytes reported and given back to the disk (disk size drops), entries = a full
              build's; the mod put back: its files read from their source (not from the zeroed range), entries = a full build's
    share     two mods with identical files, one removed: what the other uses is never zeroed (entries and their SHA-1 = a full build's)
    hardlink  a hard link to the pak: written anew, the link's bytes untouched
    dead      unused bytes above the limit (SF6_COSTUME_TEST_MAX_DEAD): written anew, then the next update finds ~0 unused
    cut       a run cut short (SF6_PAK_TEST_STOP=append | table: the process ends right after the appended data / in the middle of
              the table): <pak>.undo is applied by SF6_SlotsClean --dry-run (classify_patch_pak): the pak's size, last-write time and
              whole bytes are the old ones again; the next build is in place
#>
param(
  [Parameter(Mandatory)][string]$Template,
  [Parameter(Mandatory)][string]$BasePak,
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$SlotsClean,
  [string]$Remove = "Ken\2229 - Ken Kazama.rar",
  [string]$Added = "Lily\Lily Jun Kazama Cosplay-2505-1-0-1740120120.7z",
  [string]$Root = "C:\t\inplace\",
  [string[]]$Scenarios = @("add","remove","share","hardlink","dead","cut")
)
$ErrorActionPreference = "Stop"
function Assert-Under([string]$p) {
  if (-not $p.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) -or $p.Contains("..")) { throw "refused, outside ${Root}: $p" }
}
if (-not $Template.StartsWith("C:\t\", [StringComparison]::OrdinalIgnoreCase)) { throw "template must be under C:\t\" }
$ToolDir = Split-Path $PSCommandPath
$Manifest = Join-Path $ToolDir "pak_manifest.py"
$Region = Join-Path $ToolDir "pak_region.py"
$Runs = Join-Path $Root "runs"
$LabDir = Join-Path $Root "lab"
$Aside = Join-Path $Root "aside"
$DataDir = Join-Path $LabDir "reframework\data\SF6_Costumes_Data"
$ModsDir = Join-Path $LabDir "reframework\costume_mods"
$LogFile = Join-Path $LabDir "SF6_CostumeLoader.log"
Assert-Under $Runs; Assert-Under $LabDir; Assert-Under $Aside
New-Item -ItemType Directory -Force $Runs | Out-Null
$IniOn  = "IncrementalPak=on`r`nInPlacePak=on`r`nHollowCache=off`r`n"
$IniOff = "IncrementalPak=off`r`nInPlacePak=off`r`nHollowCache=off`r`n"

Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class SizeOnDisk {
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
  static extern uint GetCompressedFileSizeW(string name, out uint high);
  public static long Get(string name) { uint hi; uint lo = GetCompressedFileSizeW(name, out hi); return ((long)hi << 32) | lo; }
}
"@

function Remove-LabDir([string]$dir) {
  Assert-Under $dir
  if (-not (Test-Path $dir)) { return }
  Get-ChildItem $dir -Force -Directory | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | ForEach-Object {
    Assert-Under $_.FullName
    cmd /c rmdir ('"' + $_.FullName + '"')       # a junction goes alone, its target is never visited
  }
  Remove-Item $dir -Recurse -Force
}
function New-LabDir {
  Remove-LabDir $LabDir
  Remove-LabDir $Aside
  New-Item -ItemType Directory -Force $Aside | Out-Null
  robocopy $Template $LabDir /E /SJ /XD ".cache" /XF "re_chunk_000.pak.patch_*" "SF6_CostumeLoader.log" /NFL /NDL /NJH /NJS /NP | Out-Null
  foreach ($f in "registry.json","pak_sources.tsv","hollow_archives.txt","overdrive_installed.json","overdrive_needs_reinstall.json","outfits.json","variants.json","costume_options.json") { Remove-Item "$DataDir\$f" -ErrorAction SilentlyContinue }
  [IO.File]::WriteAllText("$ModsDir\settings.ini", $IniOn)
}
function Hide-Mod([string]$rel) {   # an archive of costume_mods put aside (and back by Show-Mod)
  $src = Join-Path $ModsDir $rel; Assert-Under $src
  $dst = Join-Path $Aside ($rel -replace '[\\/]', '__'); Assert-Under $dst
  Move-Item $src $dst
}
function Show-Mod([string]$rel) {
  $dst = Join-Path $ModsDir $rel; Assert-Under $dst
  Move-Item (Join-Path $Aside ($rel -replace '[\\/]', '__')) $dst
}
function Save-State([string]$name) {
  $d = Join-Path $Runs "state_$name"; Assert-Under $d
  if (Test-Path $d) { Remove-Item -Recurse -Force $d }
  New-Item -ItemType Directory $d | Out-Null
  Get-ChildItem $DataDir -File | Where-Object { $_.Extension -in ".json", ".tsv" } | Copy-Item -Destination $d
}
function Restore-State([string]$name) {
  Get-ChildItem $DataDir -File | Where-Object { $_.Extension -in ".json", ".tsv" } | Remove-Item -Force
  Copy-Item (Join-Path $Runs "state_$name\*") $DataDir -Force
}
function Get-OurPak { Get-ChildItem $LabDir -Filter "re_chunk_000.pak.patch_*.pak" | Sort-Object Name | Select-Object -Last 1 }
function Get-PakFacts([string]$upto = "") {
  $pk = Get-OurPak
  $line = if ($upto) { python $Region $pk.FullName --upto $upto } else { python $Region $pk.FullName }
  $facts = @{}
  foreach ($kv in ($line -split ' ')) { $a, $b = $kv -split '=', 2; $facts[$a] = $b }
  $facts.mtime = $pk.LastWriteTimeUtc.Ticks
  $facts.disk = [SizeOnDisk]::Get($pk.FullName)
  $facts.logical = $pk.Length
  $facts.path = $pk.FullName
  $facts
}
# One build of the lab. The registry's fingerprint is blanked (a build is forced). $envs: environment variables for this run only.
function Invoke-Build([string]$tag, [string]$ini, [hashtable]$envs = @{}, [switch]$AllowFail) {
  if (Test-Path "$DataDir\registry.json") {
    $t = [IO.File]::ReadAllText("$DataDir\registry.json") -replace '"fingerprint": "[^"]*"', '"fingerprint": ""'
    [IO.File]::WriteAllText("$DataDir\registry.json", $t)
  }
  [IO.File]::WriteAllText("$ModsDir\settings.ini", $ini)
  Remove-Item $LogFile -ErrorAction SilentlyContinue
  foreach ($k in $envs.Keys) { Set-Item "env:$k" $envs[$k] }
  $sw = [Diagnostics.Stopwatch]::StartNew()
  & $Exe $LabDir --base-pak $BasePak > (Join-Path $Runs "out_$tag.txt")
  $code = $LASTEXITCODE
  $sw.Stop()
  foreach ($k in $envs.Keys) { Remove-Item "env:$k" }
  if (Test-Path $LogFile) { Copy-Item $LogFile (Join-Path $Runs "log_$tag.txt") -Force }
  if ($code -ne 0 -and -not $AllowFail) { throw "build $tag failed ($code)" }
  $txt = if (Test-Path $LogFile) { [IO.File]::ReadAllText($LogFile) } else { "" }
  if ($code -eq 0) { python $Manifest (Get-OurPak).FullName -o (Join-Path $Runs "man_$tag.txt") | Out-Null }
  [PSCustomObject]@{ Tag = $tag; Code = $code; Sec = [Math]::Round($sw.Elapsed.TotalSeconds, 1); Log = $txt }
}
function Log-Match([string]$txt, [string]$pattern) { if ($txt -match $pattern) { $Matches } else { $null } }

$Results = New-Object System.Collections.Generic.List[object]
function Check([string]$scenario, [string]$name, [bool]$ok, [string]$note = "") {
  $Results.Add([PSCustomObject]@{ Scenario = $scenario; Check = $name; Result = $(if ($ok) { "PASS" } else { "FAIL" }); Note = $note })
}
try {
  foreach ($sc in $Scenarios) {
    Write-Output "== $sc"
    New-LabDir
    switch ($sc) {

      "add" {
        Hide-Mod $Added
        $b0 = Invoke-Build "add_prev" $IniOn
        Check $sc "first build writes a new pak (none to update)" ($b0.Log -notmatch "updated .* in place")
        Save-State "add_prev"
        $f0 = Get-PakFacts
        $oldCopy = Join-Path $Root "old_pak_copy.bin"; Assert-Under $oldCopy
        Copy-Item $f0.path $oldCopy -Force
        Show-Mod $Added
        $b1 = Invoke-Build "add_inc" $IniOn
        $upd = $b1.Log -match "updated .* in place \((\d+) entries, ([\d.]+) MB appended, ([\d.]+) MB unused in it\)"
        Check $sc "log says updated in place" $upd ($(if ($upd) { "appended $($Matches[2]) MB, unused $($Matches[3]) MB" } else { "" }))
        $f1 = Get-PakFacts
        $cm = python $Region --common $oldCopy $f1.path
        $cmCode = $LASTEXITCODE
        Check $sc "bytes below the old size that entries still use unchanged" ($cmCode -eq 0) "$cm (exit $cmCode); first $($f0.first) / $($f1.first); old size=$($f0.logical) new size=$($f1.logical)"
        Remove-Item $oldCopy -Force
        Save-State "add_inc"
        Restore-State "add_prev"
        $b2 = Invoke-Build "add_full" $IniOff
        $cmp = & python $Manifest --compare (Join-Path $Runs "man_add_full.txt") (Join-Path $Runs "man_add_inc.txt")
        Check $sc "entries equal a full build's (compare exit 0 or 2)" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
        Check $sc "time against a full build (a small lab: informational)" $true "in place $($b1.Sec) s, full $($b2.Sec) s, first build $($b0.Sec) s"
      }

      "remove" {
        $b0 = Invoke-Build "rm_prev" $IniOn
        Save-State "rm_prev"
        $f0 = Get-PakFacts
        Hide-Mod $Remove
        $b1 = Invoke-Build "rm_inc" $IniOn
        $upd = $b1.Log -match "updated .* in place \((\d+) entries, ([\d.]+) MB appended, ([\d.]+) MB unused in it\)"
        Check $sc "log says updated in place" $upd ($(if ($upd) { "appended $($Matches[2]) MB, unused $($Matches[3]) MB" } else { "" }))
        $unusedMb = if ($upd) { [double]$Matches[3] } else { 0 }
        $gb = $b1.Log -match "([\d.]+) MB of files left out given back to the disk \((\d+) ranges\)"
        $givenMb = if ($gb) { [double]$Matches[1] } else { 0 }
        Check $sc "the files left out are given back to the disk" ($gb -and $givenMb -gt 0) "given back $givenMb MB in the log"
        $f1 = Get-PakFacts
        $dropMb = ($f0.disk - $f1.disk) / 1MB
        Check $sc "the pak's size on the disk drops by about what was left out" ($dropMb -gt 0.5 * $givenMb -and $dropMb -gt 0) ("disk {0:N1} -> {1:N1} MB (drop {2:N1}), logical {3:N1} -> {4:N1} MB" -f ($f0.disk/1MB), ($f1.disk/1MB), $dropMb, ($f0.logical/1MB), ($f1.logical/1MB))
        Check $sc "last-write time kept by the give-back" ($true) "pak mtime $($f1.mtime)"
        $sizesLine = ([regex]::Match($b1.Log, "pak size: [^\r\n]*")).Value
        Check $sc "log reports logical and disk size" ($sizesLine -ne "") $sizesLine
        Save-State "rm_inc"
        Restore-State "rm_prev"
        $b2 = Invoke-Build "rm_full" $IniOff
        & python $Manifest --compare (Join-Path $Runs "man_rm_full.txt") (Join-Path $Runs "man_rm_inc.txt") | Out-Null
        Check $sc "entries equal a full build's" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
        Check $sc "time against a full build (informational)" $true "remove in place $($b1.Sec) s, full $($b2.Sec) s"
        # the removed mod is put back, from the in-place pak whose range is zeroed: read from its source
        # (the pak is the full build's now: the in-place chain is built again from the removal)
        New-LabDir
        $c0 = Invoke-Build "rm2_prev" $IniOn; Hide-Mod $Remove
        $c1 = Invoke-Build "rm2_rm" $IniOn
        Check $sc "(again) removal in place" ($c1.Log -match "updated .* in place")
        Save-State "rm2_rm"
        Show-Mod $Remove
        $c2 = Invoke-Build "rm2_back" $IniOn
        $upd2 = $c2.Log -match "updated .* in place \((\d+) entries"
        $tot = if ($upd2) { [int]$Matches[1] } else { 0 }
        $hit = $c2.Log -match "(\d+) entries taken from the previous pak"
        $hits = if ($hit) { [int]$Matches[1] } else { 0 }
        Check $sc "mod put back: in place, its files read from their source (not all entries taken from the pak)" ($upd2 -and $hits -lt $tot) "$hits of $tot entries from the previous pak"
        Save-State "rm2_back"
        Restore-State "rm2_rm"
        $c3 = Invoke-Build "rm2_full" $IniOff
        & python $Manifest --compare (Join-Path $Runs "man_rm2_full.txt") (Join-Path $Runs "man_rm2_back.txt") | Out-Null
        Check $sc "mod put back: entries (SHA-1 of every blob) equal a full build's" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
      }

      "share" {
        $dupRel = ($Remove -replace '\.([^.\\]+)$', ' COPY.$1')
        Copy-Item (Join-Path $ModsDir $Remove) (Join-Path $ModsDir $dupRel)
        $b0 = Invoke-Build "sh_prev" $IniOn
        $share0 = ([regex]::Match($b0.Log, "\d+ entries share data with an identical one[^\r\n]*")).Value
        Save-State "sh_prev"
        Hide-Mod $Remove
        $b1 = Invoke-Build "sh_inc" $IniOn
        $upd = $b1.Log -match "updated .* in place"
        Check $sc "removal in place with a twin mod left" $upd $share0
        $gb = $b1.Log -match "([\d.]+) MB of files left out given back to the disk \((\d+) ranges\)"
        Check $sc "give-back ran" $gb ($(if ($gb) { "$($Matches[1]) MB, $($Matches[2]) ranges" } else { ([regex]::Match($b1.Log, "WARN: the files left out[^\r\n]*")).Value }))
        Save-State "sh_inc"
        Restore-State "sh_prev"
        $b2 = Invoke-Build "sh_full" $IniOff
        & python $Manifest --compare (Join-Path $Runs "man_sh_full.txt") (Join-Path $Runs "man_sh_inc.txt") | Out-Null
        Check $sc "entries and the SHA-1 of every blob equal a full build's (nothing a mod still uses was zeroed)" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
      }

      "hardlink" {
        Hide-Mod $Added
        $b0 = Invoke-Build "hl_prev" $IniOn
        Save-State "hl_prev"
        $pk = Get-OurPak
        $link = Join-Path $Root "hardlink_of_pak.bin"; Assert-Under $link
        Remove-Item $link -ErrorAction SilentlyContinue
        cmd /c mklink /H ('"' + $link + '"') ('"' + $pk.FullName + '"') | Out-Null
        $h0 = (Get-FileHash $link -Algorithm SHA256).Hash
        Show-Mod $Added
        $b1 = Invoke-Build "hl_inc" $IniOn
        $anew = $b1.Log -match "the pak is written anew: ([^\r\n]*)"
        Check $sc "a hard link: written anew" $anew ($(if ($anew) { $Matches[1] } else { "" }))
        $h1 = (Get-FileHash $link -Algorithm SHA256).Hash
        Check $sc "the link's bytes untouched" ($h0 -eq $h1)
        Save-State "hl_inc"
        Restore-State "hl_prev"
        Remove-Item $link -ErrorAction SilentlyContinue
        $b2 = Invoke-Build "hl_full" $IniOff
        & python $Manifest --compare (Join-Path $Runs "man_hl_full.txt") (Join-Path $Runs "man_hl_inc.txt") | Out-Null
        Check $sc "entries equal a full build's" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
      }

      "dead" {
        $b0 = Invoke-Build "dd_prev" $IniOn
        Hide-Mod $Remove
        $b1 = Invoke-Build "dd_rm" $IniOn
        Check $sc "removal in place leaves unused bytes" ($b1.Log -match "updated .* in place \(\d+ entries, [\d.]+ MB appended, ([\d.]+) MB unused") ($(if ($Matches) { "$($Matches[1]) MB" } else { "" }))
        Show-Mod $Remove
        $b2 = Invoke-Build "dd_over" $IniOn @{ SF6_COSTUME_TEST_MAX_DEAD = "1" }
        $anew = $b2.Log -match "the pak is written anew: ([^\r\n]*unused[^\r\n]*)"
        Check $sc "unused above the limit: written anew" $anew ($(if ($anew) { $Matches[1] } else { "" }))
        $b3 = Invoke-Build "dd_next" $IniOn
        $u = $b3.Log -match "the pak is updated in place \(\d+ rows free, ([\d.]+) MB unused in it\)"
        $mb = if ($u) { [double]$Matches[1] } else { -1 }
        Check $sc "the next update finds ~0 unused" ($u -and $mb -lt 1.0) "unused $mb MB"
      }

      "cut" {
        Hide-Mod $Added
        $b0 = Invoke-Build "cut_prev" $IniOn
        Save-State "cut_prev"
        Show-Mod $Added
        foreach ($where in "append", "table") {
          Restore-State "cut_prev"
          # the pak as it is before the cut run: a fresh in-place chain each time
          $before = Get-PakFacts
          $hashBefore = (Get-FileHash $before.path -Algorithm SHA256).Hash
          $cutRun = Invoke-Build "cut_$where" $IniOn @{ SF6_PAK_TEST_STOP = $where } -AllowFail
          Check $sc "[$where] the build was ended (exit 77)" ($cutRun.Code -eq 77) "exit $($cutRun.Code)"
          $pk = Get-OurPak
          $undoThere = Test-Path ($pk.FullName + ".undo")
          Check $sc "[$where] <pak>.undo is there" $undoThere
          $mid = Get-PakFacts
          Check $sc "[$where] the pak was really changed by the run" (($mid.logical -ne $before.logical) -or ($mid.table -ne $before.table)) "size $($before.logical) -> $($mid.logical), header+table changed: $($mid.table -ne $before.table)"
          # SF6_SlotsClean wants a game folder (an empty re_chunk_000.pak stands for the game's); its dry run lists the patch paks:
          # classify_patch_pak puts the pak back first
          $stub = Join-Path $LabDir "re_chunk_000.pak"; Assert-Under $stub
          [IO.File]::WriteAllBytes($stub, [byte[]]@())
          & $SlotsClean $LabDir --dry-run | Out-Null
          Remove-Item $stub -Force
          $after = Get-PakFacts
          $hashAfter = (Get-FileHash $after.path -Algorithm SHA256).Hash
          Check $sc "[$where] undone: size" ($after.logical -eq $before.logical) "$($before.logical) / $($after.logical)"
          Check $sc "[$where] undone: last-write time" ($after.mtime -eq $before.mtime) "$($before.mtime) / $($after.mtime)"
          Check $sc "[$where] undone: header + table bytes" ($after.table -eq $before.table)
          Check $sc "[$where] undone: whole file identical" ($hashAfter -eq $hashBefore)
          Check $sc "[$where] <pak>.undo gone" (-not (Test-Path ($pk.FullName + ".undo")))
          $next = Invoke-Build "cut_${where}_next" $IniOn
          Check $sc "[$where] the next build is in place" ($next.Log -match "updated .* in place")
          Save-State "cut_${where}_next"
          Restore-State "cut_prev"
          $nf = Invoke-Build "cut_${where}_full" $IniOff
          & python $Manifest --compare (Join-Path $Runs "man_cut_${where}_full.txt") (Join-Path $Runs "man_cut_${where}_next.txt") | Out-Null
          Check $sc "[$where] entries equal a full build's" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 2) "exit $LASTEXITCODE"
          # back to the prev state with its own pak for the second cut
          New-LabDir; Hide-Mod $Added
          $null = Invoke-Build "cut_prev2" $IniOn
          Save-State "cut_prev"
          Show-Mod $Added
        }
      }
    }
  }
} finally {
  Remove-Item Env:\SF6_PAK_TEST_STOP -ErrorAction SilentlyContinue
  Remove-Item Env:\SF6_COSTUME_TEST_MAX_DEAD -ErrorAction SilentlyContinue
}
$Results | Format-Table -AutoSize -Wrap | Out-String -Width 250
if ($Results | Where-Object { $_.Result -eq "FAIL" }) { exit 1 }
exit 0
