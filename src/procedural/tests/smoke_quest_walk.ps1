# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [ValidateSet('director','quest','secrets','combat','combat-secrets','obsidian','obsidian-global')][string]$Mode = 'quest',
    [int]$Seed = 12345,
    [switch]$Both,
    [switch]$Export,
    [int]$SimulationSeed = 7654,
    [string]$RuntimeDirectory = 'build-runtime-phase1.2.5'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path .).Path
$rt = Join-Path $root $RuntimeDirectory
$format = if ($Export) { 'export' } else { 'memory' }
$work = Join-Path $rt "walk-$Mode-$format-$Seed-$SimulationSeed"
$stage = Join-Path $work 'resource'
New-Item -ItemType Directory -Force $work,$stage | Out-Null
$tests = Join-Path $root 'build-procedural-tests/Release/bloom_proc_tests.exe'
$modeArg = switch ($Mode) {
    'director' {'--director-walk'}
    'secrets' {'--quest-secrets'}
    'combat' {'--combat-walk'}
    'combat-secrets' {'--combat-secrets'}
    'obsidian' {'--obsidian-walk'}
    'obsidian-global' {'--obsidian-global-walk'}
    default {'--quest-walk'}
}
$lines = & $tests $modeArg $Seed
if ($LASTEXITCODE -ne 0 -or !$lines.Count) { throw 'Missing native route trace.' }
$routes = @(@(), @())
$shortcuts = @(@(), @())
$barriers = @(@(), @())
foreach ($line in $lines) {
    $map,$x,$y,$angle = $line.Split(' ')
    if ($x -eq 'shortcut') { $shortcuts[[int]$map] += $y; continue }
    if ($x -eq 'barrier') { $barriers[[int]$map] += $y; continue }
    $routes[[int]$map] += "return ($x,$y,$angle);"
}
$script = @('version "4.10"',(Get-Content "$root/src/procedural/tests/quest_driver.zs" -Raw),
    'class BloomWalkRoutes : BloomWalkPlayer {')
$combat = $Mode -like 'combat*' -or $Mode -like 'obsidian*'
if ($combat) { $script += 'override bool CombatReplay() { return true; }' }
$script += 'override Vector3 Waypoint(int route, int step) {'
foreach ($map in 0,1) {
    $script += "if (route == $map) { switch (step) {"
    for ($i=0; $i -lt $routes[$map].Count; $i++) {
        $script += "case ${i}: $($routes[$map][$i])"
    }
    $script += '} }'
}
$script += 'return (0,0,-99); }'
$script += 'override bool MarkedSector(int route, int sector, bool shortcut) {'
foreach ($map in 0,1) {
    foreach ($id in $shortcuts[$map]) { $script += "if (route == $map && sector == $id && shortcut) return true;" }
    foreach ($id in $barriers[$map]) { $script += "if (route == $map && sector == $id && !shortcut) return true;" }
}
$script += 'return false; } }'
$script | Set-Content "$stage/ZSCRIPT" -Encoding ASCII
'GameInfo { PlayerClasses = "BloomWalkRoutes" }' | Set-Content "$stage/MAPINFO" -Encoding ASCII
Compress-Archive -Path "$stage/*" -DestinationPath "$work/input.zip" -Force
$pk3 = "$work/input.pk3"
Copy-Item -LiteralPath "$work/input.zip" -Destination $pk3 -Force

$modeFlag = switch ($Mode) {
    'obsidian-global' {'-obsidian-native -procglobalgrower -skill 2'}
    'obsidian' {'-obsidian-native -skill 2'}
    'director' {'-procdirector'}
    default { if ($combat) {'-proccombat -skill 2'} else {'-procprogression'} }
}
$exportFlag = if ($Export) {'-procexport'} else {''}
$exe = Join-Path $rt 'uzdoom.exe'
New-Item -ItemType Directory "$work/saves" -Force | Out-Null
$argsLine = '-iwad "{0}/wads/Doom2.wad" -file "{1}" -noautoload -noautoexec -config "{2}/walk.ini" -savedir "{2}/saves" -stdout -nosound -window -width 640 -height 480 -procedural {3} -procrooms 8 -procvertical 0 -procspacing 0 -seed {4} -rngseed {5} {6} +set use_mouse 0' -f $root,$pk3,$work,$modeFlag,$Seed,$SimulationSeed,$exportFlag
$out = "$work/stdout.log"
$err = "$work/stderr.log"
$p = Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
$null = $p.Handle
$limit = [DateTime]::UtcNow.AddMinutes(7)
$lastMap = if ($Both) {'BLOOM WALK ARRIVED MAP02'} else {'^BPR002 - '}
try {
    do {
        if ($p.HasExited) { throw "Game exited $($p.ExitCode) before walking to the exit. See $out and $err" }
        Start-Sleep -Milliseconds 500
        $ready = Select-String -LiteralPath $out -Pattern $lastMap -Quiet
    } until ($ready -or [DateTime]::UtcNow -ge $limit)
    if (!$ready) { throw "Timed out walking to the exit. See $out and $err" }
    $expected = if ($Mode -in 'secrets','combat-secrets') { '2/2' } elseif ($Mode -eq 'director') { '0/0' } else { '0/2' }
    $found = @(Select-String -LiteralPath $out -Pattern "BLOOM WALK EXIT BPR00[12] SECRETS $expected")
    $required = if ($Both) {2} else {1}
    if ($found.Count -ne $required) { throw "Wrong secret counter in $out" }
    $found
    if ($combat) {
        $combats = @(Select-String -LiteralPath $out -Pattern 'BLOOM COMBAT EXIT BPR00[12] KILLS [1-9][0-9]*/[0-9]+ HEALTH [1-9]')
        if ($combats.Count -ne $required) { throw 'The combat route did not survive both movement and native attacks.' }
        $combats
        if (!(Select-String -LiteralPath $out -Pattern 'BLOOM COMBAT SHOTGUN BPR001' -Quiet)) {
            throw 'The player did not collect the planned weapon.'
        }
        if (!(Select-String -LiteralPath $out -Pattern 'BLOOM COMBAT ACTIVATED BPR00[12]' -Quiet)) {
            throw 'No delayed monster group became active.'
        }
        if ($Mode -eq 'combat-secrets' -and !(Select-String -LiteralPath $out -Pattern '(?i)berserk' -Quiet)) {
            throw 'The player did not collect a secret reward.'
        }
    }
    if ($Mode -in 'quest','secrets') {
        if (!(Select-String -LiteralPath $out -Pattern 'BLOOM WALK LOCK PROBE BPR001' -Quiet)) {
            throw 'The route did not try the locked gate before taking a key.'
        }
        if (!(Select-String -LiteralPath $out -Pattern '(?i)necesitas.*tarjeta|you need.*(key|card)' -Quiet)) {
            throw 'The native engine did not report the missing key.'
        }
        if (!(Select-String -LiteralPath $out -Pattern 'BLOOM WALK CROSSED BARRIER BPR001' -Quiet)) {
            throw 'The player did not cross a native floor barrier after it lowered.'
        }
        if ($Seed -eq 12345 -and !(Select-String -LiteralPath $out -Pattern 'BLOOM WALK CROSSED SHORTCUT BPR001' -Quiet)) {
            throw 'The acceptance route did not cross the opened shortcut.'
        }
    }
    $publications = @(Select-String -LiteralPath $out -Pattern 'simulation RNG unchanged')
    if ($publications.Count -lt 2) { throw 'Expected publication of both maps with unchanged simulation RNG.' }
    $wads = @(Get-ChildItem -LiteralPath $work -Recurse -Filter '*.wad')
    if ($Export) {
        if ($wads.Count -ne 2) { throw 'Expected both PWADs.' }
        $wads | Get-FileHash | Select-Object Hash,Path
    } elseif ($wads.Count) { throw 'The memory-only run created a WAD.' }
} finally {
    if (!$p.HasExited) { Stop-Process -Id $p.Id }
}
