# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [Parameter(Mandatory)][string]$Reference,
    [string]$RuntimeDirectory = 'build-runtime-phase1.2.7'
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path .).Path
$rt=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$exe=Join-Path $rt 'uzdoom.exe'
$iwad=(Resolve-Path 'wads/Doom2.wad').Path
$referenceFile=(Resolve-Path -LiteralPath $Reference).Path
$comparison=(New-Item -ItemType Directory -Force "$rt/comparison-final").FullName
$artifacts=(New-Item -ItemType Directory -Force "$rt/udb-samples").FullName

function Invoke-Map([string]$Name,[string]$Flags,[string]$Map,[switch]$Capture)
{
    $work=(New-Item -ItemType Directory -Force "$comparison/$Name").FullName
    $cfg="$work/sample.cfg"
    $ini="$work/run.ini"
    if (!(Test-Path -LiteralPath $ini)) {
        @('[GlobalSettings]','vid_preferbackend=0') | Set-Content -LiteralPath $ini -Encoding ASCII
    }
    $actions='set wipetype 0; wait 70; currentpos; '
    if ($Capture) {
        $target=$work.Replace('\','/')
        $actions += ('set am_cheat 2; togglemap; wait 10; am_gobig; wait 20; screenshot "{0}/02-automap.png"; togglemap; wait 30; screenshot "{0}/01-spawn.png"; wait 20; ' -f $target)
    }
    ($actions+'quit') | Set-Content -LiteralPath $cfg -Encoding ASCII
    $argsLine='-iwad "{0}" -noautoload -noautoexec -nosound -window -stdout -config "{1}/run.ini" -savedir "{1}" -skill 3 {2} +exec "{3}"' -f $iwad,$work,$Flags,$cfg
    $out="$work/stdout.log"
    $p=Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList $argsLine -WindowStyle Hidden -RedirectStandardOutput $out -RedirectStandardError "$work/stderr.log" -PassThru
    $null=$p.Handle
    if (!$p.WaitForExit(50000)) { Stop-Process -Id $p.Id; throw "$Name timed out. See $out" }
    $log=Get-Content -LiteralPath $out -Raw
    if ($p.ExitCode -ne 0 -or !$log.Contains("$Map -") -or !$log.Contains('Current player position:')) {
        throw "$Name failed with exit $($p.ExitCode). See $out"
    }
    if ($Flags -match '(?:^|\s)-obsidian-native(?:\s|$)' -and !$log.Contains('simulation RNG unchanged')) {
        throw "$Name did not verify simulation RNG."
    }
    if ($Capture -and (!(Test-Path "$work/01-spawn.png") -or !(Test-Path "$work/02-automap.png"))) {
        throw "$Name did not capture both views. See $out"
    }
    $work
}

$native='-procedural -obsidian-native -procrooms 8 -procvertical 1 -procspacing 2 -procdetail 2 -seed 12345'
$a=Invoke-Map 'bloom-native' "$native -procexport -rngseed 7654" 'BPR001' -Capture
$b=Invoke-Map 'repeat-export' "$native -procexport -rngseed 9999" 'BPR001'
$memory=Invoke-Map 'memory-only' "$native -rngseed 7654" 'BPR001'
if (Get-ChildItem -LiteralPath $memory -Recurse -Filter '*.wad') { throw 'Memory mode created a WAD.' }
$export=@(Get-ChildItem "$a/build-procedural-generated" -Filter 'obsidian-native-*.wad')
$repeat=@(Get-ChildItem "$b/build-procedural-generated" -Filter 'obsidian-native-*.wad')
if ($export.Count -ne 1 -or $repeat.Count -ne 1) { throw 'Expected one PWAD from each export.' }
$hash=(Get-FileHash -LiteralPath $export[0].FullName).Hash
if ($hash -ne (Get-FileHash -LiteralPath $repeat[0].FullName).Hash) { throw 'PWAD differs with simulation seed.' }
$sample=Join-Path $artifacts 'BPR001-obsidian-native-12345.wad'
Copy-Item -LiteralPath $export[0].FullName -Destination $sample -Force
$external=Invoke-Map 'external-pwad' ('-file "{0}" +map BPR001' -f $sample) 'BPR001'
$doom2=Invoke-Map 'doom2' '+map MAP01' 'MAP01'
$bloom=Invoke-Map 'bloom' ('-file "{0}/wads/bloom.pk3" +map BLM01' -f $root) 'BLM01'
"Verified native memory, external PWAD, Doom II and BlooM original."
"Native PWAD SHA-256 $hash"
$ref=Invoke-Map 'obsidian-v20' ('-file "{0}" +map MAP01' -f $referenceFile) 'MAP01' -Capture
"Compared reference and native captures in $ref and $a"
