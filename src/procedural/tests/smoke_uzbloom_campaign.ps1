# UZBloom procedural game (PROCINFO): automated checks in the engine.
#   menu       New Game -> mode menu and the procedural episode menu (screenshots)
#   episode    -procgame 1: map 1, exit to map 2 (generated on the way), save
#   load       a new process loads that savegame: the map is generated again
#   hub        the hub sample mod: hub -> episode 1 (2 maps, Cyberdemon boss)
#              -> back to the hub, whose portal closes
#   classic    Doom II MAP01 without the procedural game
# Usage: .\src\procedural\tests\smoke_uzbloom_campaign.ps1 [-Seed 4242] [-RuntimeDirectory build-runtime-phase1.3-uzbloom]
param(
    [string]$RuntimeDirectory = 'build-runtime-phase1.3-uzbloom',
    [string]$Seed = '4242',
    [string]$OutputDirectory = 'build-runtime-phase1.3-uzbloom/smoke-campaign'
)
$ErrorActionPreference = 'Stop'
$rt = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
$exe = Join-Path $rt 'uzbloom.exe'
$iwad = (Resolve-Path 'wads/Doom2.wad').Path
$out = (New-Item -ItemType Directory -Force $OutputDirectory).FullName
$sample = Join-Path $out 'uzbloom-hub-sample.pk3'
python -I src/procedural/tests/make_uzbloom_hub_sample.py $sample
if ($LASTEXITCODE -ne 0) { throw 'cannot build the hub sample' }

function Invoke-UZBloom([string]$name, [string]$extra, [string]$actions)
{
    $work = (New-Item -ItemType Directory -Force "$out/$name").FullName
    $target = $work.Replace('\', '/')
    @('[GlobalSettings]', 'vid_preferbackend=0') | Set-Content -LiteralPath "$work/run.ini" -Encoding ASCII
    ($actions -replace '\{dir\}', $target) | Set-Content -LiteralPath "$work/run.cfg" -Encoding ASCII
    $argsLine = '-iwad "{0}" -noautoload -noautoexec -nosound -window -stdout -config "{1}/run.ini" -savedir "{1}" {2} +exec "{1}/run.cfg"' -f $iwad, $target, $extra
    $log = "$work/stdout.log"
    $start = Get-Date
    $p = Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$work/stderr.log" -PassThru
    $null = $p.Handle
    if (!$p.WaitForExit(300000)) { Stop-Process -Id $p.Id; throw "$name timed out. See $log" }
    $text = Get-Content -LiteralPath $log -Raw
    [pscustomobject]@{ Name = $name; Exit = $p.ExitCode; Seconds = [int]((Get-Date) - $start).TotalSeconds; Text = $text; Dir = $work }
}

function Check([object]$run, [string[]]$patterns)
{
    $missing = @($patterns | Where-Object { $run.Text -notmatch $_ })
    $ok = $run.Exit -eq 0 -and $missing.Count -eq 0
    "{0}: exit {1}, {2} s, {3}" -f $run.Name, $run.Exit, $run.Seconds, $(if ($ok) { 'OK' } else { 'FAIL, missing: ' + ($missing -join ' | ') })
    $script:failed = $script:failed -or -not $ok
}
$script:failed = $false
# A PROCINFO loaded with -file replaces the engine's: one episode of three
# maps without the intermission (the single player statistics screen waits
# for a key, which console commands cannot press).
$procinfo = Join-Path $out 'procinfo.txt'
@'
procedural { enabled = true  seed = random  menu = "Test" }
defaults
{
	param "float_size" = "Progressive"
	param "float_level_lower_bound" = 16
	param "float_level_upper_bound" = 30
	param "bool_pistol_starts" = 0
}
episode { name = "Test episode"  maps = 3  intermission = false  config "theme" = "urban" }
'@ | Set-Content -LiteralPath $procinfo -Encoding ASCII

$menu = Invoke-UZBloom 'menu' '' 'set wipetype 0; wait 30; menu_game; wait 20; screenshot "{dir}/01-mode-menu.png"; wait 5; openmenu UZBloomProcedural; wait 20; screenshot "{dir}/02-procedural-episodes.png"; wait 5; quit'
Check $menu @('PROCINFO of .*uzbloom\.pk3: 3 procedural episodes')
"  screenshots: " + (@(Get-ChildItem "$($menu.Dir)/*.png").Count)

$first = Invoke-UZBloom 'default' "-skill 3 -procgame 3 -seed $Seed" 'set wipetype 0; wait 70; currentpos; screenshot "{dir}/01-map1.png"; quit'
Check $first @("procedural game, seed $Seed", 'PE3M1 ".*" \(episode 3, map 1 of 7\)', 'Current player position')

$episode = Invoke-UZBloom 'episode' "-skill 3 -file `"$procinfo`" -procgame -seed $Seed" 'set wipetype 0; wait 70; currentpos; screenshot "{dir}/01-map1.png"; changemap +; wait 70; currentpos; screenshot "{dir}/02-map2.png"; save procedural.zds "procedural"; wait 20; quit'
Check $episode @("procedural game, seed $Seed", 'PE1M1 ".*" \(episode 1, map 1 of 3\)', 'PE1M2 ".*" \(episode 1, map 2 of 3\)', 'Current player position', '(Game saved|Partida guardada)')

# a new process loads the savegame (from its own -savedir)
$loadDir = (New-Item -ItemType Directory -Force "$out/load").FullName
Copy-Item -LiteralPath (Join-Path $episode.Dir 'procedural.zds') -Destination $loadDir -Force
$load = Invoke-UZBloom 'load' "-file `"$procinfo`"" 'set wipetype 0; wait 10; load procedural.zds; wait 60; currentpos; screenshot "{dir}/01-loaded.png"; quit'
Check $load @("procedural game, seed $Seed", 'PE1M2 ".*" \(episode 1, map 2 of 3\)', 'Current player position')
$before = ([regex]::Matches($episode.Text, 'Current player position: \(([^)]*)\)') | Select-Object -Last 1).Groups[1].Value
$after = ([regex]::Matches($load.Text, 'Current player position: \(([^)]*)\)') | Select-Object -First 1).Groups[1].Value
"  position at save: $before; after load: $after"

$hub = Invoke-UZBloom 'hub' "-skill 3 -file `"$sample`" -procgame -seed $Seed" 'set wipetype 0; wait 40; changemap PE1M1; wait 100; changemap +; wait 70; screenshot "{dir}/01-boss-map.png"; changemap +; wait 60; screenshot "{dir}/02-hub.png"; quit'
Check $hub @('PROCINFO of .*uzbloom-hub-sample\.pk3: 2 procedural episodes, hub UZBHUB', 'UZBHubSample: map UZBHUB active 1 episodes 2 done 0/0', 'UZBHubSample: map PE1M2 .* cyberdemons [1-9]', 'portal of episode 1 closed', 'UZBHubSample: map UZBHUB active 1 episodes 2 done 1/0 \(1\)')

$classic = Invoke-UZBloom 'classic' '-skill 3 +map MAP01' 'wait 40; currentpos; quit'
Check $classic @('Current player position')

# a classic game after a procedural one in the same process gets the textures back
$back = Invoke-UZBloom 'back-to-classic' "-skill 3 -procgame 2 -seed $Seed" 'set wipetype 0; wait 40; map MAP01; wait 40; currentpos; screenshot "{dir}/01-map01.png"; quit'
Check $back @('PE2M1 ".*" \(episode 2, map 1 of 7\)', 'the procedural game ended; textures restored', 'MAP01 - ', 'Current player position')
if ($classic.Text -match 'procedural game, seed') { 'classic: FAIL, a procedural game started'; $script:failed = $true }

if ($script:failed) { throw 'UZBloom campaign checks failed' }
