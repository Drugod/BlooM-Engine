# SPDX-License-Identifier: GPL-3.0-or-later
# Run from the repository root after staging the local phase runtime and C++ test executable.
param([switch]$ClassicOnly, [switch]$SkipClassic, [string]$RuntimeDirectory = 'build-runtime-phase1.2.4a')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path .).Path
$rt = Join-Path $root $RuntimeDirectory
$exe = Join-Path $rt 'uzdoom.exe'
$tests = Join-Path $root 'build-procedural-tests/Release/bloom_proc_tests.exe'
foreach ($folder in 'config','saves','logs','memory','legacy','export-a','export-b','examples') {
    New-Item -ItemType Directory -Path (Join-Path $rt $folder) -Force | Out-Null
}
foreach ($file in $exe,$tests,(Join-Path $root 'wads/Doom2.wad'),(Join-Path $root 'wads/bloom.pk3')) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Required local test file missing: $file" }
}
function Run-Case($label, $work, $extra, $commands, $markers, $iwad = 'Doom2.wad')
{
    $cfg = Join-Path $rt "$label.cfg"
    "set cl_blockcheats 0; set disableautosave 1; set use_mouse 0; set m_yaw 0; $commands" | Set-Content $cfg -Encoding ASCII
    $out = Join-Path $rt "logs/$label.stdout.log"
    $err = Join-Path $rt "logs/$label.stderr.log"
    $argsLine = "-iwad `"$root/wads/$iwad`" -noautoload -noautoexec -config `"$rt/config/$label.ini`" -savedir `"$rt/saves`" -stdout $extra +exec `"$cfg`""
    $p = Start-Process -FilePath $exe -WorkingDirectory (Join-Path $rt $work) -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
    $null = $p.Handle
    if (!$p.WaitForExit(28000)) { Stop-Process -Id $p.Id; throw "$label timed out. See $out" }
    if ($p.ExitCode -ne 0) { Get-Content $out -Tail 14; Get-Content $err -Tail 8; throw "$label exit $($p.ExitCode)" }
    $log = Get-Content $out -Raw
    foreach ($needle in $markers) { if (!$log.Contains($needle)) { Get-Content $out -Tail 18; throw "$label missing $needle" } }
    "$label exit 0"
    Get-Content $out | Select-String 'rooms, .*connections|stair routes,|Current player position:'
}
function Run-Classic
{
    $plain = 'wait 60; currentpos; quit'
    $failures = @()
    foreach ($case in @(
        @('DOOM.WAD','E1M1'), @('Doom1.wad','E1M1'), @('Doom3.wad','E1M1'),
        @('DOOM2_steam_ver.WAD','MAP01'), @('freedoom.wad','MAP01'), @('HERETIC.WAD','E1M1'),
        @('HEXEN.WAD','MAP01'), @('STRIFE1.WAD','MAP01'),
        @('Plutonia.wad','MAP01'), @('Tnt.wad','MAP01')
    )) {
        $iwad,$map = $case
        if (Test-Path -LiteralPath "$root/wads/$iwad") {
            try { Run-Case "classic-$iwad" memory "+map $map" $plain @("$map -",'Current player position:') $iwad }
            catch { $failures += "$iwad $($_.Exception.Message)" }
        }
    }
    if (Test-Path -LiteralPath "$root/wads/HEXDD.WAD") {
        try { Run-Case classic-HEXDD memory "-file `"$root/wads/HEXDD.WAD`" +map MAP33" $plain @('MAP33 -','Current player position:') 'HEXEN.WAD' }
        catch { $failures += "HEXDD.WAD $($_.Exception.Message)" }
    }
    if ($failures.Count) { throw ($failures -join [Environment]::NewLine) }
}
if ($ClassicOnly) { Run-Classic; return }
function Detail-Transitions($rooms,$vertical,$detail) {
    $points = & $tests --detail-exits $rooms $vertical $detail
    if ($LASTEXITCODE -ne 0 -or $points.Count -ne 2) { throw 'Cannot find detail exits' }
    "wait 60; warp $($points[0]); wait 12; +use; wait 4; -use; wait 47; warp $($points[1]); wait 12; +use; wait 4; -use; wait 40; quit"
}
$p = & $tests --detail-probe
if ($LASTEXITCODE -ne 0 -or $p.Count -ne 4) { throw 'Cannot find physical detail probes' }
$commands = 'wait 60'
foreach ($line in $p[1..3]) {
    $x,$y,$edge,$direction,$axis = $line.Split(' ')
    $move = if ($axis -eq 'Y') { if ([int]$direction -gt 0) { 'forward' } else { 'back' } } else { if ([int]$direction -gt 0) { 'moveright' } else { 'moveleft' } }
    $ticks = if ($line -eq $p[3]) { 9 } else { 19 }
    $commands += "; warp $x $y; wait 12; currentpos; +$move; wait $ticks; -$move; wait 10; currentpos; wait 38"
}
Run-Case detail-movement memory "-procedural -proclevel -procdetail 3 -seed $($p[0]) -rngseed 2345" "$commands; quit" @('BPR001 -','simulation RNG unchanged','procedural detail:')
$positions = @(Get-Content "$rt/logs/detail-movement.stdout.log" | Select-String 'Current player position:' | ForEach-Object {
    if ($_ -match 'position: \((-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)\)') {
        [PSCustomObject]@{ X=[double]$Matches[1]; Y=[double]$Matches[2]; Z=[double]$Matches[3] }
    }
})
if ($positions.Count -ne 6) { throw 'Missing physical position samples' }
for ($i=0; $i -lt 3; $i++) {
    $x,$y,$edge,$direction,$axis = $p[$i+1].Split(' ')
    $before,$after = $positions[2*$i],$positions[2*$i+1]
    $distance = ($after.$axis - [int]$edge)*[int]$direction
    "Probe $i seam $edge, signed terminal distance $distance, floor $($before.Z) -> $($after.Z)"
    if ([Math]::Abs(($before.$axis - [int]$edge)*[int]$direction + 24) -gt 1) { throw 'Probe starts at wrong distance from seam' }
    if ($i -eq 0 -and ($distance -gt -15 -or $distance -lt -23)) { throw 'Window failed collision test' }
    if ($i -eq 1 -and $distance -lt 16) { throw 'Player could not cross into the courtyard' }
    if ($i -eq 2 -and ($distance -lt 1 -or $after.Z - $before.Z -ne 16)) { throw 'Player could not climb the platform' }
}
foreach ($case in @(@(5,0,1),@(10,1,2),@(20,2,3))) {
    $rooms,$vertical,$detail = $case
    Run-Case "detail-$rooms-v$vertical-a$detail" memory "-procedural -proclevel -procrooms $rooms -procvertical $vertical -procdetail $detail -seed 12345" (Detail-Transitions $rooms $vertical $detail) @('BPR001 -','BPR002 -','MAP02 -','simulation RNG unchanged','procedural detail:')
    Run-Case "example-$rooms" examples "-procedural -proclevel -procrooms $rooms -procvertical $vertical -procdetail $detail -seed 12345 -procexport" 'wait 60; currentpos; quit' @('BPR001 -','exported ')
}
if (@(Get-ChildItem "$rt/memory" -Recurse -Filter '*.wad').Count) { throw 'Normal execution wrote a WAD' }
Run-Case audit-clearance memory '-procedural -proclevel -procrooms 10 -procvertical 1 -procdetail 3 -procclearance 192 -seed 12345' 'wait 60; currentpos; quit' @('BPR001 -','simulation RNG unchanged','procedural detail:')
$walk = Detail-Transitions 10 1 2
foreach ($sample in 'a','b') {
    $rng = if ($sample -eq 'a') { 7654 } else { 9999 }
    Run-Case "detail-export-$sample" "export-$sample" "-procedural -proclevel -procvertical 1 -procdetail 2 -seed 12345 -rngseed $rng -procexport" $walk @('BPR001 -','BPR002 -','MAP02 -','simulation RNG unchanged','exported ')
}
$generated = @(Get-ChildItem "$rt/export-a/build-procedural-generated" -Filter '*detail-v2*.wad')
if ($generated.Count -ne 2) { throw 'Expected two exports' }
foreach ($file in $generated) {
    $a = Get-FileHash $file.FullName
    $b = Get-FileHash "$rt/export-b/build-procedural-generated/$($file.Name)"
    if ($a.Hash -ne $b.Hash) { throw 'Export hash differs' }
    "$($file.Name) SHA256 $($a.Hash)"
}
$external = ($generated | Where-Object Name -Like '*BPR001*').FullName
$externalNext = ($generated | Where-Object Name -Like '*BPR002*').FullName
$plain = 'wait 60; currentpos; quit'
Run-Case external memory "-file `"$external`" `"$externalNext`" +map BPR001" $walk @('BPR001 -','BPR002 -','MAP02 -')

Run-Case flat legacy '-procedural -proclevel -seed 12345 -procexport' $plain @('BPR001 -')
Run-Case shapes legacy '-procedural -procshapes -seed 12345 -procexport' $plain @('BPR001 -','native architectural grammar.')
Run-Case root legacy '-procedural -procgrammar -seed 12345 -procexport' $plain @('BPR001 -','native ROOT_L1 grammar.')
Run-Case rectangle legacy '-procedural -seed 12345 -procexport' $plain @('BPR001 -','(256.000,256.000')
$old=@{
 'level-v1-r10-s2-w2-d8-b45-l35-BPR001-12345.wad'='8A028F2AB8B21AC2AB13F541FEFA61E34056F72279642A1CFEF49BA2AAA0100A'
 'shapes-v1-BPR001-12345.wad'='3F4C926B9E570B6434C68DEF56973DEB33D37A0ADF2ADB9FF1BC2EEED41B187E'
 'root-l1-v1-BPR001-12345.wad'='29DC5AFAA706F4C9A945876C425167374A786135AA6EAB7527865B813681255F'
 'room-v2-BPR001-12345.wad'='462FF710F40B03ECD0CDFA73E42E941868377B4DD01421E42B18D28B21F16C77'
}
foreach ($entry in $old.GetEnumerator()) {
    $now=Get-FileHash (Join-Path $rt "legacy/build-procedural-generated/$($entry.Key)")
    if ($now.Hash -ne $entry.Value) { throw "Legacy hash changed: $($entry.Key) ($($now.Hash))" }
    "Legacy $($entry.Key) matched SHA256 $($now.Hash)"
}
Run-Case doom2 memory '+map MAP01' $plain @('MAP01 -','Current player position:')
Run-Case bloom memory "-file `"$root/wads/bloom.pk3`" +map BLM01" $plain @('BLM01 -','Current player position:')
Run-Case legacy-vertical legacy '-procedural -proclevel -procvertical 2 -seed 12345 -procexport' $plain @('BPR001 -','stair routes')
$verticalHash=(Get-FileHash "$rt/legacy/build-procedural-generated/level-v1-r10-s2-w2-d8-b45-l35-v2-h64-c80-st75-lf25-p16-t1-q2-BPR001-12345.wad").Hash
if ($verticalHash -ne '1D7CC57361B48A01FFBB1D81F491383DA051D545D39C2381E6D4D86D8DD5B622') { throw 'Legacy vertical hash differs' }
"Legacy intense vertical matched SHA256 $verticalHash"


function Check-Floors($label, $expected)
{
    $out = Join-Path $rt "logs/$label.stdout.log"
    $floors=@(Get-Content $out | Select-String 'Current player position:' | ForEach-Object {
        if ($_ -match 'floorheight: (-?[0-9.]+)') { [double]$Matches[1] }
    })
    "$label floor sequence: $($floors -join ', ')"
    if ($floors.Count -ne $expected.Count) { throw "$label floor count mismatch" }
    for ($i=0; $i -lt $floors.Count; $i++) {
        if ([Math]::Abs($floors[$i] - $expected[$i]) -gt 0.01) { throw "$label floor mismatch at sample $i" }
    }
}
$p=(& $tests --probe stairs 3).Split(' ')
Run-Case stairs memory "-procedural -proclevel -procvertical 2 -procdetail 3 -procstairs 100 -proclifts 0 -seed $($p[0]) -rngseed 7654" "wait 50; warp $($p[1]) $($p[2]); wait 12; currentpos; +forward; wait 38; -forward; wait 10; currentpos; +back; wait 46; -back; wait 10; currentpos; quit" @('BPR001 -','simulation RNG unchanged')
Check-Floors stairs @([int]$p[4],[int]$p[5],[int]$p[4])
$p=(& $tests --probe lift 3).Split(' ')
Run-Case lift memory "-procedural -proclevel -procvertical 2 -procdetail 3 -procstairs 0 -proclifts 100 -seed $($p[0]) -rngseed 7654" "wait 50; warp $($p[1]) $($p[2]); wait 12; currentpos; +use; wait 4; -use; wait 29; +forward; wait 14; -forward; wait 126; currentpos; +forward; wait 21; -forward; wait 10; currentpos; warp $($p[1]) $($p[3]); wait 10; turn180; wait 8; +use; wait 4; -use; wait 29; +forward; wait 14; -forward; wait 10; currentpos; +forward; wait 22; -forward; wait 8; currentpos; quit" @('BPR001 -','simulation RNG unchanged')
Check-Floors lift @([int]$p[4],[int]$p[5],[int]$p[5],[int]$p[4],[int]$p[4])
if (!$SkipClassic) { Run-Classic }
