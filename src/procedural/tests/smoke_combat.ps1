# SPDX-License-Identifier: GPL-3.0-or-later
param([string]$RuntimeDirectory = 'build-runtime-phase1.2.6')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path .).Path
$runtime = Join-Path $root $RuntimeDirectory
$work = (New-Item -ItemType Directory -Force "$runtime/combat-smoke").FullName
$iwad = Join-Path $root 'wads/Doom2.wad'
$exe = Join-Path $runtime 'uzdoom.exe'
$cfg = "$work/inspect.cfg"
'wait 50; monsternum; currentpos; quit' | Set-Content -LiteralPath $cfg -Encoding ASCII

function Invoke-CombatProbe([string]$Name,[string]$Flags,[string]$Map)
{
    $case = (New-Item -ItemType Directory -Force "$work/$Name").FullName
    $line = '-iwad "{0}" -noautoload -noautoexec -config "{1}/test.ini" -savedir "{1}" -stdout -nosound -window {2} +exec "{3}"' -f $iwad,$case,$Flags,$cfg
    $out = "$case/stdout.log"
    $process = Start-Process -FilePath $exe -WorkingDirectory $case -ArgumentList $line -WindowStyle Hidden -PassThru -RedirectStandardOutput $out -RedirectStandardError "$case/stderr.log"
    $null = $process.Handle
    if (!$process.WaitForExit(35000)) { Stop-Process -Id $process.Id; throw "$Name timed out. See $out" }
    $text = Get-Content -LiteralPath $out -Raw
    if ($process.ExitCode -ne 0 -or !$text.Contains("$Map -") -or !$text.Contains('Current player position:') -or $text -notmatch '(?m)^(\d+) match\(s\) found') {
        throw "$Name did not load the expected map and monster count. See $out"
    }
    $count = [int]$Matches[1]
    if ($Flags -match '-proccombat' -and !$text.Contains('simulation RNG unchanged')) {
        throw "$Name did not verify RNG isolation."
    }
    [pscustomobject]@{
        Case = $Name
        Monsters = $count
        Wads = @(Get-ChildItem -LiteralPath $case -Recurse -Filter '*.wad')
    }
}

$flags = '-procedural -proccombat -procrooms 8 -procvertical 0 -procspacing 0 -seed 12345'
$low = Invoke-CombatProbe 'low' "$flags -proccombatprofile 0 -skill 2" 'BPR001'
$normal = Invoke-CombatProbe 'normal' "$flags -proccombatprofile 1 -skill 3" 'BPR001'
$high = Invoke-CombatProbe 'high' "$flags -proccombatprofile 2 -skill 4" 'BPR001'
if ($low.Monsters -ge $normal.Monsters -or $normal.Monsters -ge $high.Monsters -or $low.Wads.Count -or $normal.Wads.Count -or $high.Wads.Count) {
    throw 'Expected increasing native counts and no WAD in memory-only cases.'
}
$low,$normal,$high | Select-Object Case,Monsters
$a = Invoke-CombatProbe 'export-a' "$flags -skill 3 -procexport -rngseed 7654" 'BPR001'
$b = Invoke-CombatProbe 'export-b' "$flags -skill 3 -procexport -rngseed 9999" 'BPR001'
if ($a.Wads.Count -ne 1 -or $b.Wads.Count -ne 1) { throw 'Expected one explicit BPR001 export in each case.' }
$hash = Get-FileHash -LiteralPath $a.Wads[0].FullName
if ($hash.Hash -ne (Get-FileHash -LiteralPath $b.Wads[0].FullName).Hash) { throw 'Exports differ across simulation seeds.' }
$hash | Select-Object Hash,Path
$external = Invoke-CombatProbe 'external' ('-file "{0}" +map BPR001 -skill 3' -f $a.Wads[0].FullName) 'BPR001'
if ($external.Monsters -ne $a.Monsters) { throw 'The external PWAD changed the native monster count.' }
$external | Select-Object Case,Monsters
