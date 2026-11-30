# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [string]$RuntimeDirectory='build-runtime-phase1.2.8',
    [string]$ReferenceDirectory='build-phase128-reference',
    [int[]]$Seeds=@(12345,19287,42),
    [switch]$TraceReferences
)
$ErrorActionPreference='Stop'
$rt=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$ref=(Resolve-Path -LiteralPath $ReferenceDirectory).Path
$iwad=(Resolve-Path -LiteralPath 'wads/Doom2.wad').Path
$label=if($TraceReferences){'comparison-traced'}else{'comparison'}
$area=(New-Item -ItemType Directory -Force "$rt/$label").FullName
$targetSamples=if($TraceReferences){"$area/samples"}else{"$rt/udb-samples"}
$portfolio=(New-Item -ItemType Directory -Force $targetSamples).FullName
$metrics=@()
$failed=@()
function Run-Map([string]$Directory,[string]$Flags,[string]$Map,[bool]$Capture)
{
    $dir=(New-Item -ItemType Directory -Force $Directory).FullName
    $out="$dir/stdout.log"
    @('[GlobalSettings]','vid_preferbackend=0') | Set-Content -LiteralPath "$dir/settings.ini" -Encoding ASCII
    $actions='set wipetype 0; wait 70; currentpos; '
    if($Capture) {
        $target=$dir.Replace('\','/')
        $actions += ('set am_cheat 2; togglemap; wait 15; am_gobig; wait 25; screenshot "{0}/plan.png"; togglemap; wait 35; screenshot "{0}/spawn.png"; wait 15; ' -f $target)
    }
    ($actions+'quit') | Set-Content -LiteralPath "$dir/capture.cfg" -Encoding ASCII
    $arg='-iwad "{0}" -noautoload -noautoexec -nosound -window -stdout -config "{1}/settings.ini" -savedir "{1}" -skill 3 {2} +exec "{1}/capture.cfg"' -f $iwad,$dir,$Flags
    $p=Start-Process -FilePath "$rt/uzdoom.exe" -WorkingDirectory $dir -ArgumentList $arg -WindowStyle Hidden -PassThru -RedirectStandardOutput $out -RedirectStandardError "$dir/stderr.log"
    $null=$p.Handle
    if(!$p.WaitForExit(43000)){Stop-Process -Id $p.Id; throw "Timed out in $dir"}
    $log=Get-Content -LiteralPath $out -Raw
    if($p.ExitCode -ne 0 -or !$log.Contains("$Map -") -or !$log.Contains('Current player position:')) {
        throw "Expected player position in $dir (exit $($p.ExitCode))."
    }
    if($Capture -and (!(Test-Path "$dir/plan.png") -or !(Test-Path "$dir/spawn.png"))) {
        throw "Missing screenshots in $dir."
    }
    return $log
}

foreach($seed in $Seeds) {
    $directory=(New-Item -ItemType Directory -Force "$area/$seed").FullName
    $referenceName=if($TraceReferences){"trace-$seed.wad"}else{"obsidian-v20-$seed.wad"}
    $referenceLog=if($TraceReferences){'trace.log'}else{'generation.log'}
    $original=(Resolve-Path -LiteralPath "$ref/$seed/$referenceName").Path
    $generation=Get-Content -LiteralPath "$ref/$seed/$referenceLog" -Raw
    $rooms=([regex]::Matches($generation,'ZONE_\d+\s*:\s*rooms:(\d+)') |
        ForEach-Object { [int]$_.Groups[1].Value } | Measure-Object -Sum).Sum
    if($rooms -lt 8 -or $rooms -gt 20) { throw "Reference seed $seed has unsupported room count $rooms." }
    $flags="-procedural -obsidian-native -procglobalgrower -procrooms $rooms -procvertical 1 -procspacing 2 -procdetail 2 -seed $seed"
    $log=Run-Map "$directory/bloom" "$flags -procexport -rngseed 7654" 'BPR001' $true
    if(!$log.Contains('simulation RNG unchanged') -or !$log.Contains('BlooM Obsidian Global:')) {
        throw "Global Grower or RNG marker missing for $seed."
    }
    $export=@(Get-ChildItem "$directory/bloom/build-procedural-generated" -Filter '*.wad')
    if($export.Count -ne 1){throw "Missing PWAD for $seed."}
    $sample="$portfolio/BPR001-obsidian-global-$seed.wad"
    Copy-Item -LiteralPath $export[0].FullName -Destination $sample -Force
    if($seed -eq $Seeds[0]) {
        $memory=Run-Map "$directory/memory" "$flags -rngseed 7654" 'BPR001' $false
        if(!$memory.Contains('simulation RNG unchanged') -or (Get-ChildItem "$directory/memory" -Recurse -Filter '*.wad')){
            throw 'Memory-only publication failed.'
        }
        $repeat=Run-Map "$directory/repeated" "$flags -procexport -rngseed 9999" 'BPR001' $false
        $other=Get-ChildItem "$directory/repeated/build-procedural-generated" -Filter '*.wad'
        $hash=(Get-FileHash -LiteralPath $sample).Hash
        if($hash -ne (Get-FileHash -LiteralPath $other.FullName).Hash){throw 'Repeated PWAD differs.'}
        $external=Run-Map "$directory/external" ('-file "{0}" +map BPR001' -f $sample) 'BPR001' $false
        if($external.Contains('published BPR001')){throw 'External load used the provider.'}
        "Memory, export, external loading and SHA-256 $hash verified."
    }
    $geometry=& "$PSScriptRoot/compare_obsidian_geometry.ps1" -Wad @($original,$sample) -PreviewDirectory "$directory/plans"
    $timing=[regex]::Match($generation,'TOTAL TIME:\s*([\d.]+)').Groups[1].Value
    $report=[regex]::Match($log,'BlooM procedural: (\d+) rooms, (\d+) connections, .*?, ([\d.]+) ms\. Exit')
    if(!$report.Success){throw "Missing engine report for $seed."}
    $refLinks=$null
    if($TraceReferences) {
        $refRooms=[regex]::Matches($generation,'(?m)^BLOOM_REFERENCE_ROOM ').Count
        $refLinks=[regex]::Matches($generation,'(?m)^BLOOM_REFERENCE_LINK ').Count
        if($refRooms -ne $rooms -or !$refLinks){throw "Incomplete reference room trace for $seed."}
    }
    $metrics += [pscustomobject]@{
        Seed=$seed
        Rooms=$rooms
        ReferenceSeconds=$timing
        NativeMilliseconds=$report.Groups[3].Value
        RoomLinks=[int]$report.Groups[2].Value
        RoomCycles=[int]$report.Groups[2].Value-$rooms+1
        ReferenceRoomLinks=$refLinks
        ReferenceRoomCycles=$(if($TraceReferences){$refLinks-$rooms+1}else{$null})
        Geometry=@($geometry)
    }
    $metrics | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$area/metrics.json" -Encoding UTF8
    try {
        $captured=Run-Map "$directory/obsidian-v20" ('-file "{0}" +map MAP01' -f $original) 'MAP01' $true
        "Seed $seed, both captures and plans."
    } catch {
        $failed+=$seed
        "Seed $seed original capture error $($_.Exception.Message)"
    }
}
$null=Run-Map "$area/doom2" '+map MAP01' 'MAP01' $false
$mod=(Resolve-Path -LiteralPath 'wads/bloom.pk3').Path
$null=Run-Map "$area/bloom-original" ('-file "{0}" +map BLM01' -f $mod) 'BLM01' $false
"Doom II and BlooM original loaded with exit 0."
if($failed.Count) { throw "Uncaptured original maps $($failed -join ', ')." }
