# SPDX-License-Identifier: GPL-3.0-or-later
param([string]$RuntimeDirectory = 'build-runtime-phase1.2.4b')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path .).Path
$runtime = Join-Path $root $RuntimeDirectory
$exe = Join-Path $runtime 'uzdoom.exe'
$tests = Join-Path $root 'build-procedural-tests/Release/bloom_proc_tests.exe'
$iwad = Join-Path $root 'wads/Doom2.wad'
foreach ($dir in 'config','saves','logs','director-memory','director-export-a','director-export-b') {
    New-Item -ItemType Directory -Path (Join-Path $runtime $dir) -Force | Out-Null
}

function Run-DirectorCase($name, $work, $arguments, $commands, $expected) {
    $cfg = Join-Path $runtime "$name.cfg"
    $out = Join-Path $runtime "logs/$name.stdout.log"
    $err = Join-Path $runtime "logs/$name.stderr.log"
    "set cl_blockcheats 0; set disableautosave 1; set use_mouse 0; set m_yaw 0; $commands" | Set-Content -LiteralPath $cfg -Encoding ASCII
    $argsLine = '-iwad "{0}" -noautoload -noautoexec -config "{1}/config/{2}.ini" -savedir "{1}/saves" -stdout {3} +exec "{4}"' -f $iwad,$runtime,$name,$arguments,$cfg
    $options = @{
        FilePath = $exe
        WorkingDirectory = Join-Path $runtime $work
        ArgumentList = $argsLine
        RedirectStandardOutput = $out
        RedirectStandardError = $err
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    $process = Start-Process @options
    $null = $process.Handle
    if (!$process.WaitForExit(49000)) { Stop-Process -Id $process.Id; throw "$name timed out. See $out" }
    if ($process.ExitCode -ne 0) { throw "$name exited $($process.ExitCode). See $out and $err" }
    $log = Get-Content -LiteralPath $out -Raw
    foreach ($marker in $expected) {
        if (!$log.Contains($marker)) { throw "$name missing $marker. See $out" }
    }
    "$name exit 0"
    Get-Content -LiteralPath $out | Select-String 'BlooM Director:|Current player position:'
}

$points = & $tests --director 12345
if ($LASTEXITCODE -ne 0 -or $points.Count -ne 2) { throw 'Could not find Director progression.' }
$probe = & $tests --director-probe 12345
if ($LASTEXITCODE -ne 0 -or $probe.Count -ne 3) { throw 'Could not find both door faces.' }
$obj = $probe[0]
$walk = ''
foreach ($line in $probe[1..2]) {
    $x,$y,$edge,$direction,$axis = $line.Split(' ')
    $move = if ($axis -eq 'Y') {
        if ([int]$direction -gt 0) { 'forward' } else { 'back' }
    } else {
        if ([int]$direction -gt 0) { 'moveright' } else { 'moveleft' }
    }
    $walk += "; warp $x $y; wait 12; currentpos; +$move; wait 18; -$move; wait 10; currentpos; wait 38"
}
$use = '+use; wait 4; -use'
$flags = '-procedural -procdirector -seed 12345'
$doors = "wait 60$walk; warp $obj; wait 12; $use; wait 88$walk; quit"
Run-DirectorCase director-doors director-memory "$flags -rngseed 7654" $doors @('BPR001 - BlooM Engine - Director','simulation RNG unchanged')
$positions = @(Get-Content -LiteralPath (Join-Path $runtime 'logs/director-doors.stdout.log') |
    Select-String 'Current player position:' | ForEach-Object {
        if ($_ -match 'position: \((-?[0-9.]+),(-?[0-9.]+),') {
            [PSCustomObject]@{ X=[double]$Matches[1]; Y=[double]$Matches[2] }
        }
    })
if ($positions.Count -ne 8) { throw 'Missing door collision samples.' }
foreach ($i in 0,1) {
    $x,$y,$edge,$direction,$axis = $probe[1+$i].Split(' ')
    $closed = ($positions[1+2*$i].$axis - [int]$edge)*[int]$direction
    $opened = ($positions[5+2*$i].$axis - [int]$edge)*[int]$direction
    "Gate $i, distance to threshold: $closed before use, $opened after use"
    if ($closed -gt -15 -or $closed -lt -23 -or $opened -lt 20) { throw "Gate $i did not block and reopen as planned." }
}

$route = 'wait 60'
foreach ($line in $points) {
    $ox,$oy,$ex,$ey = $line.Split(' ')[0..3]
    $route += "; warp $ox $oy; wait 12; $use; wait 88; warp $ex $ey; wait 12; $use; wait 60"
}
$route += '; quit'
$chain = @('BPR001 - BlooM Engine - Director','BPR002 - BlooM Engine - Director','MAP02 -')
Run-DirectorCase director-memory director-memory "$flags -rngseed 7654" $route ($chain + 'simulation RNG unchanged')
if (@(Get-ChildItem (Join-Path $runtime 'director-memory') -Recurse -Filter '*.wad').Count) {
    throw 'Director generated a WAD during normal play.'
}
Run-DirectorCase director-export-a director-export-a "$flags -rngseed 7654 -procexport" $route ($chain + 'exported ')
Run-DirectorCase director-export-b director-export-b "$flags -rngseed 9999 -procexport" $route ($chain + 'exported ')
$maps = @(Get-ChildItem "$runtime/director-export-a/build-procedural-generated" -Filter 'director-v1-*.wad')
if ($maps.Count -ne 2) { throw 'Expected two Director exports.' }
foreach ($map in $maps) {
    $hash = (Get-FileHash -LiteralPath $map.FullName).Hash
    $other = (Get-FileHash -LiteralPath "$runtime/director-export-b/build-procedural-generated/$($map.Name)").Hash
    if ($hash -ne $other) { throw "Non-reproducible export $($map.Name)" }
    "$($map.Name) SHA256 $hash"
}
$first = ($maps | Where-Object Name -Like '*BPR001*').FullName
$second = ($maps | Where-Object Name -Like '*BPR002*').FullName
$external = '-file "{0}" "{1}" +map BPR001' -f $first,$second
Run-DirectorCase director-external director-memory $external $route $chain
Run-DirectorCase director-flat director-memory "$flags -procrooms 6 -procvertical 0 -procdetail 0" 'wait 60; currentpos; quit' @('BPR001 - BlooM Engine - Director','simulation RNG unchanged')
