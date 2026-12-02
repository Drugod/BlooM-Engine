# UZBloom prefab assembler (FASE 1.5): checks in the engine.
#   sample     Doom II + the generic prefab sample (no mod): map 1, exit to map 2, save
#   load       a new process loads that savegame: the map is assembled again
#   bloom      BlooM + rooms cut from its maps (local test PK3): maps 1 and 2
#   vanilla    without a prefab PK3 the engine's PROCINFO still uses Obsidian v20
#   classic    Doom II MAP01 without the procedural game
# Usage: .\src\procedural\tests\smoke_prefab_assembler.ps1 [-Seed 4242] [-RuntimeDirectory build-runtime-phase1.5]
#   [-BloomPrefabs build-phase15/bloom-prefab-test.pk3] (the BlooM run is skipped when it or wads/bloom.pk3 is missing)
param(
    [string]$RuntimeDirectory = 'build-runtime-phase1.5',
    [string]$Seed = '4242',
    [string]$OutputDirectory = 'build-runtime-phase1.5/smoke-prefabs',
    [string]$Sample = 'build-phase15/prefab-sample.pk3',
    [string]$BloomPrefabs = 'build-phase15/bloom-prefab-test.pk3'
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
    # -procexport must create its folder in a runtime that does not have it yet
    if (Test-Path -LiteralPath "$work/build-procedural-generated") { Remove-Item -Recurse -Force -LiteralPath "$work/build-procedural-generated" }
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
    foreach ($m in [regex]::Matches($run.Text, '(UZBloom prefabs: [^\r\n]*|  verified: [^\r\n]*|UZBloom: \d+ prefabs[^\r\n]*|UZBloom: PE\d+M\d+ "[^\r\n]*|BSP generation took[^\r\n]*)')) { "  " + $m.Value }
    $script:failed = $script:failed -or -not $ok
}
$script:failed = $false
$bad = @('NOT VERIFIED', 'could not be verified', 'cannot generate', 'Script error', 'Unknown thing type')

# the sample with Doom II alone (its PROCINFO has no intermission between maps,
# so changemap goes straight to map 2)
$sampleRun = Invoke-UZBloom 'sample' "-skill 3 -file `"$samplePk3`" -procgame -seed $Seed -procexport" 'set wipetype 0; wait 70; currentpos; screenshot "{dir}/01-map1.png"; changemap +; wait 70; currentpos; screenshot "{dir}/02-map2.png"; save prefabs.zds "prefabs"; wait 20; quit'
Check $sampleRun @("procedural game, seed $Seed", 'prefab assembler with 2 prefab WADs', 'UZBloom: 24 prefabs, 24 usable', 'PE1M1 ".*" \(episode 1, map 1 of 7\)', 'PE1M2 ".*" \(episode 1, map 2 of 7\)', 'verified: geometry valid', 'Current player position', '(Game saved|Partida guardada)', "exported build-procedural-generated/PE1M1-$Seed\.wad") $bad
if (!(Test-Path -LiteralPath "$($sampleRun.Dir)/build-procedural-generated/PE1M2-$Seed.wad")) { '  export: FAIL, PE1M2 not written'; $script:failed = $true } else { '  export: PE1M1 and PE1M2 written to a new folder' }

$loadDir = (New-Item -ItemType Directory -Force "$out/load").FullName
Copy-Item -LiteralPath (Join-Path $sampleRun.Dir 'prefabs.zds') -Destination $loadDir -Force
$load = Invoke-UZBloom 'load' "-file `"$samplePk3`"" 'set wipetype 0; wait 10; load prefabs.zds; wait 60; currentpos; screenshot "{dir}/01-loaded.png"; quit'
Check $load @("procedural game, seed $Seed", 'PE1M2 ".*" \(episode 1, map 2 of 7\)', 'Current player position') $bad
$before = ([regex]::Matches($sampleRun.Text, 'Current player position: \(([^)]*)\)') | Select-Object -Last 1).Groups[1].Value
$after = ([regex]::Matches($load.Text, 'Current player position: \(([^)]*)\)') | Select-Object -First 1).Groups[1].Value
"  position at save: $before; after load (60 tics later): $after"
# the savegame rebuilds the same map: the same assembly report for map 2
$saved = ([regex]::Matches($sampleRun.Text, 'UZBloom prefabs: [^\r\n]*') | Select-Object -Last 1).Value
$rebuilt = ([regex]::Matches($load.Text, 'UZBloom prefabs: [^\r\n]*') | Select-Object -First 1).Value
if ($saved -ne $rebuilt -or !$saved) { '  load: FAIL, another map'; $script:failed = $true } else { '  load: the same map rebuilt' }

$bloomMod = 'wads/bloom.pk3'
if ((Test-Path -LiteralPath $BloomPrefabs) -and (Test-Path -LiteralPath $bloomMod))
{
    $bloomPk3 = (Resolve-Path -LiteralPath $bloomMod).Path
    $bloomPrefabs = (Resolve-Path -LiteralPath $BloomPrefabs).Path
    $bloom = Invoke-UZBloom 'bloom' "-skill 3 -file `"$bloomPk3`" `"$bloomPrefabs`" -procgame -seed $Seed -procexport" 'set wipetype 0; wait 90; currentpos; screenshot "{dir}/01-map1.png"; changemap +; wait 90; currentpos; screenshot "{dir}/02-map2.png"; quit'
    Check $bloom @("procedural game, seed $Seed", 'prefab assembler with', 'PE1M1 ".*" \(episode 1, map 1 of 7\)', 'PE1M2 ".*"', 'verified: geometry valid', 'Current player position', "exported build-procedural-generated/PE1M1-$Seed\.wad") $bad
}
else { 'bloom: skipped (no BlooM test PK3)' }

$vanilla = Invoke-UZBloom 'vanilla' "-skill 3 -procgame 1 -seed $Seed" 'set wipetype 0; wait 70; currentpos; quit'
Check $vanilla @('PROCINFO of .*uzbloom\.pk3: 3 procedural episodes', 'PE1M1 ".*" \(episode 1, map 1 of 7\)', 'Current player position') @('prefab assembler')

$classic = Invoke-UZBloom 'classic' '-skill 3 +map MAP01' 'wait 40; currentpos; quit'
Check $classic @('Current player position')
if ($classic.Text -match 'procedural game, seed') { 'classic: FAIL, a procedural game started'; $script:failed = $true }

if ($script:failed) { throw 'UZBloom prefab assembler checks failed' }
