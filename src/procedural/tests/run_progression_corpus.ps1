# SPDX-License-Identifier: GPL-3.0-or-later
param([ValidateRange(1,4096)][int]$Seeds = 256,[string]$OutputDirectory = 'build-phase125-corpus-final')
$ErrorActionPreference = 'Stop'
$test = (Resolve-Path 'build-procedural-tests/Release/bloom_proc_tests.exe').Path
$folder = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$cases = @(
    foreach ($kind in 'director','quest') {
        $last = if ($kind -eq 'director') { 4 } else { 3 }
        foreach ($profile in 0..$last) {
            $log = Join-Path $folder "$kind-$profile"
            $process = Start-Process -FilePath $test -ArgumentList "--$kind-corpus $profile $Seeds" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$log.log" -RedirectStandardError "$log.err"
            $null = $process.Handle
            [PSCustomObject]@{ Process = $process; Log = $log }
        }
    }
)
$cases.Process | Wait-Process
$failed = @()
foreach ($case in $cases) {
    Get-Content -LiteralPath "$($case.Log).log"
    if ($case.Process.ExitCode -ne 0) { $failed += "$($case.Log).err" }
}
if ($failed.Count) { throw "Corpus failures: $($failed -join ', ')" }
