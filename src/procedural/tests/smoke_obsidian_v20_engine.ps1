# SPDX-License-Identifier: GPL-3.0-or-later
# BlooM Engine with -procedural -obsidian-v20: the native Obsidian v20 port
# generates BPR001 in memory at startup and the original UZDoom loader plays
# it. Checks the start, the simulation RNG guard and the optional export, and
# captures the spawn view and the automap.
param(
    [string]$RuntimeDirectory = 'build-runtime-phase1.2.9-v20',
    [string[]]$Seed = @('777'),
    [string]$Config = '',
    [string]$Param = '',
    [string]$OutputDirectory = 'build-runtime-phase1.2.9-v20/smoke'
)
$ErrorActionPreference = 'Stop'
$rt = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
# UZBloom (uzbloom.exe) reads the Obsidian resources from uzbloom.pk3; older
# runtimes (uzdoom.exe) from an obsidian folder
$exe = Join-Path $rt 'uzbloom.exe'
if (!(Test-Path $exe)) { $exe = Join-Path $rt 'uzdoom.exe' }
$res = Join-Path $rt 'obsidian'
$resArg = $(if (Test-Path $res) { '-obsidianres "{0}"' -f $res } else { '' })
$iwad = (Resolve-Path 'wads/Doom2.wad').Path
$out = (New-Item -ItemType Directory -Force $OutputDirectory).FullName

# -File passes '777,1' as one string: split it
$Seed = @($Seed | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
foreach ($s in $Seed) {
    $name = "seed-$s" + $(if ($Config) { '-' + ($Config -replace '[^A-Za-z0-9]+', '_') } else { '' }) + $(if ($Param) { '-' + ($Param -replace '[^A-Za-z0-9]+', '_') } else { '' })
    $work = (New-Item -ItemType Directory -Force "$out/$name").FullName
    # the engine refuses to overwrite a different earlier export
    if (Test-Path "$work/build-procedural-generated") { Remove-Item -Recurse -Force "$work/build-procedural-generated" }
    @('[GlobalSettings]', 'vid_preferbackend=0') | Set-Content -LiteralPath "$work/run.ini" -Encoding ASCII
    $target = $work.Replace('\', '/')
    $actions = 'set wipetype 0; wait 70; currentpos; ' +
        ('set am_cheat 2; togglemap; wait 10; am_gobig; wait 20; screenshot "{0}/02-automap.png"; togglemap; wait 30; screenshot "{0}/01-spawn.png"; wait 20; ' -f $target) +
        'quit'
    $actions | Set-Content -LiteralPath "$work/sample.cfg" -Encoding ASCII
    $configArg = $(if ($Config) { '-obsidianconfig "{0}"' -f $Config } else { '' }) + $(if ($Param) { ' -obsidianparam "{0}"' -f $Param } else { '' })
    $argsLine = '-iwad "{0}" -noautoload -noautoexec -nosound -window -stdout -config "{1}/run.ini" -savedir "{1}" -skill 3 -procedural -obsidian-v20 {2} {3} -seed {4} -procexport +exec "{1}/sample.cfg"' -f $iwad, $work, $resArg, $configArg, $s
    $log = "$work/stdout.log"
    $start = Get-Date
    $p = Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$work/stderr.log" -PassThru
    $null = $p.Handle
    if (!$p.WaitForExit(240000)) { Stop-Process -Id $p.Id; throw "$name timed out. See $log" }
    $text = Get-Content -LiteralPath $log -Raw
    $ok = $p.ExitCode -eq 0 -and $text.Contains('BPR001 -') -and $text.Contains('Current player position:') -and $text.Contains('simulation RNG unchanged')
    $shots = (Test-Path "$work/01-spawn.png") -and (Test-Path "$work/02-automap.png")
    $line = ($text -split "`n" | Where-Object { $_ -match 'BlooM Obsidian v20:' } | Select-Object -First 1)
    "{0}: exit {1}, started {2}, screenshots {3}, {4:N0} s; {5}" -f $name, $p.ExitCode, $ok, $shots, ((Get-Date) - $start).TotalSeconds, $line.Trim()
    if (!$ok) { throw "$name failed. See $log" }
}
