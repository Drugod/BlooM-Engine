# UZBloom, ACS scripts of the prefab pieces (FASE 1.6, part 2): checks in the engine.
# The sample of make_acs_piece_sample.py: T_START and T_ACS carry the same scripts (a map variable, tag 1, thing id
# 3, script 1 and the named script "Show"); every copy is an ACS module of its own.
#   play    map 1: runs script 1 of copy 1 twice and of copy 2 once (puke 20000, 20000, 20002: every numbered script
#           of a copy takes a number, so script 2 of copy 1 is 20001), the OPEN script 2 of copy 1 by hand (it must
#           not have run by itself before), "POLY@1" and "POLY@2" (polyobject 1 of the piece, which only T_ACS has:
#           that copy moves it 32 units east and waits for it, the other finds none), "SHOW@1" by name and script 1 of
#           the piece (which is not in the map); saves
#   load    a new process loads that savegame and runs script 1 of copy 1 again: its map variable goes on
#   classic Doom II MAP01 with the sample loaded but without the procedural game: no module of a copy
# Usage: .\src\procedural\tests\smoke_acs_pieces.ps1 [-Seed 777] [-RuntimeDirectory build-runtime-phase1.5]
#   [-Sample build-phase16/acs-piece-sample.pk3]
param(
    [string]$RuntimeDirectory = 'build-runtime-phase1.5',
    [string]$Seed = '777',
    [string]$OutputDirectory = 'build-runtime-phase1.5/smoke-acs-pieces',
    [string]$Sample = 'build-phase16/acs-piece-sample.pk3'
)
$ErrorActionPreference = 'Stop'
$rt = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
$exe = Join-Path $rt 'uzbloom.exe'
$iwad = (Resolve-Path 'wads/Doom2.wad').Path
$out = (New-Item -ItemType Directory -Force $OutputDirectory).FullName
$samplePk3 = (Resolve-Path -LiteralPath $Sample).Path

function Invoke-UZBloom([string]$name, [string]$extra, [string]$actions)
{
    $work = (New-Item -ItemType Directory -Force "$out/$name").FullName
    $target = $work.Replace('\', '/')
    @('[GlobalSettings]', 'vid_preferbackend=0') | Set-Content -LiteralPath "$work/run.ini" -Encoding ASCII
    ($actions -replace '\{dir\}', $target) | Set-Content -LiteralPath "$work/run.cfg" -Encoding ASCII
    $argsLine = '-iwad "{0}" -noautoload -noautoexec -nosound -window -stdout -config "{1}/run.ini" -savedir "{1}" {2} +developer 3 +exec "{1}/run.cfg"' -f $iwad, $target, $extra
    $log = "$work/stdout.log"
    $start = Get-Date
    $p = Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$work/stderr.log" -PassThru
    $null = $p.Handle
    if (!$p.WaitForExit(300000)) { Stop-Process -Id $p.Id; throw "$name timed out. See $log" }
    $text = Get-Content -LiteralPath $log -Raw
    [pscustomobject]@{ Name = $name; Exit = $p.ExitCode; Seconds = [int]((Get-Date) - $start).TotalSeconds; Text = $text; Dir = $work }
}

function Check([object]$run, [string[]]$patterns, [string[]]$forbidden = @())
{
    $missing = @($patterns | Where-Object { $run.Text -notmatch $_ })
    $present = @($forbidden | Where-Object { $run.Text -match $_ })
    $ok = $run.Exit -eq 0 -and $missing.Count -eq 0 -and $present.Count -eq 0
    "{0}: exit {1}, {2} s, {3}" -f $run.Name, $run.Exit, $run.Seconds, $(if ($ok) { 'OK' } else { 'FAIL, missing: ' + ($missing -join ' | ') + '; present: ' + ($present -join ' | ') })
    foreach ($m in [regex]::Matches($run.Text, '(UZBACS [^\r\n]*|UZBloom prefabs: [^\r\n]*|[^\r\n]*copies of pieces with ACS scripts[^\r\n]*|P_StartScript: [^\r\n]*|UZBloom: PE\d+M\d+ "[^\r\n]*)')) { "  " + $m.Value }
    $script:failed = $script:failed -or -not $ok
}
$script:failed = $false
$bad = @('NOT VERIFIED', 'could not be verified', 'cannot generate', 'Script error', 'has no number in the map', 'not a valid ACS module', 'ACS scripts unloaded')
$wait = 'wait 140'

$play = Invoke-UZBloom 'play' "-skill 3 -file `"$samplePk3`" -procgame -seed $Seed" "set wipetype 0; wait 70; god; notarget; wait 2; puke 20000; $wait; puke 20000; $wait; puke 20002; $wait; puke 20001; wait 5; pukename `"POLY@1`"; wait 5; pukename `"POLY@2`"; wait 140; pukename `"SHOW@1`" 9; wait 20; puke 1; wait 5; save acs.zds `"acs`"; wait 20; quit"
Check $play @("procedural game, seed $Seed", '[1-9]\d* copies of pieces with ACS scripts', 'PE1M1 ".*" \(episode 1, map 1 of 7\)', 'UZBACS show 9 things 1', 'P_StartScript: Unknown script 1\b', '(Game saved|Partida guardada)') $bad
# the copies: two runs of copy 1 (its own variable and its own pillar, raised 32 each time) and one of copy 2
$runs = @([regex]::Matches($play.Text, 'UZBACS run (\d+) things (\d+) floor (-?\d+)') | ForEach-Object { , @([int]$_.Groups[1].Value, [int]$_.Groups[2].Value, [int]$_.Groups[3].Value) })
$done = @([regex]::Matches($play.Text, 'UZBACS done (\d+) floor (-?\d+)') | ForEach-Object { , @([int]$_.Groups[1].Value, [int]$_.Groups[2].Value) })
$shows = @([regex]::Matches($play.Text, 'UZBACS show (\d+) things (\d+)') | ForEach-Object { , @([int]$_.Groups[1].Value, [int]$_.Groups[2].Value) })
$copies = [regex]::Match($play.Text, '(\d+) copies of pieces with ACS scripts')
$expectRuns = if ($copies.Success -and [int]$copies.Groups[1].Value -ge 2) { 3 } else { 2 }
$ok = $runs.Count -eq $expectRuns -and $done.Count -eq $expectRuns -and
    $runs[0][0] -eq 1 -and $runs[1][0] -eq 2 -and @($runs | Where-Object { $_[1] -ne 1 }).Count -eq 0 -and
    $done[0][1] -eq $runs[0][2] + 32 -and $runs[1][2] -eq $done[0][1] -and $done[1][1] -eq $runs[1][2] + 32 -and
    @($shows | Where-Object { $_[1] -ne 1 }).Count -eq 0
if ($expectRuns -eq 3) { $ok = $ok -and $runs[2][0] -eq 1 -and $done[2][1] -eq $runs[2][2] + 32 }
"  copies: {0}; per copy variables and tags: {1}" -f $(if ($copies.Success) { $copies.Groups[1].Value } else { '?' }), $(if ($ok) { 'OK' } else { 'FAIL' })
$script:failed = $script:failed -or -not $ok
$open = [regex]::Matches($play.Text, 'UZBACS open').Count
$beforePuke = $play.Text.IndexOf('UZBACS open') -gt $play.Text.IndexOf('script 20002 finished')
"  OPEN script: run {0} time(s), only by hand: {1}" -f $open, $(if ($open -eq 1 -and $beforePuke) { 'OK' } else { 'FAIL' })
$script:failed = $script:failed -or -not ($open -eq 1 -and $beforePuke)
$polys = @([regex]::Matches($play.Text, 'UZBACS poly (-?\d+) (-?\d+)') | ForEach-Object { , @([int]$_.Groups[1].Value, [int]$_.Groups[2].Value) })
$moved = @($polys | Where-Object { $_[0] -ne 32767 -and $_[1] -eq $_[0] + 32 }).Count
$none = @($polys | Where-Object { $_[0] -eq 32767 -and $_[1] -eq 32767 }).Count
"  polyobject: {0} copy moved it, {1} copy without one: {2}" -f $moved, $none, $(if ($polys.Count -eq 2 -and $moved -eq 1 -and $none -eq 1) { 'OK' } else { 'FAIL' })
$script:failed = $script:failed -or -not ($polys.Count -eq 2 -and $moved -eq 1 -and $none -eq 1)
$floor1 = if ($done.Count -ge 2) { $done[1][1] } else { 0 }

$loadDir = (New-Item -ItemType Directory -Force "$out/load").FullName
Copy-Item -LiteralPath (Join-Path $play.Dir 'acs.zds') -Destination $loadDir -Force
$load = Invoke-UZBloom 'load' "-file `"$samplePk3`"" "set wipetype 0; wait 10; load acs.zds; wait 5; god; notarget; wait 55; puke 20000; $wait; quit"
Check $load @("UZBACS run 3 things 1 floor $floor1\b", ('UZBACS done 3 floor {0}\b' -f ($floor1 + 32))) $bad

$classic = Invoke-UZBloom 'classic' "-skill 3 -file `"$samplePk3`" +map MAP01" 'wait 40; puke 20000; wait 5; quit'
Check $classic @('P_StartScript: Unknown script 20000') (@('procedural game, seed') + $bad)

if ($script:failed) { throw 'UZBloom ACS piece checks failed' }
