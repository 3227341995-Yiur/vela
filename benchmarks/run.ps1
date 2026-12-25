# benchmarks/run.ps1 - build the Vela benchmark harness with the current compiler
# and run it against the C++ twins. Nothing is written to the source tree except
# the harness executable beside benchmarks/run_bench.vel (ignored by git).
#
#     powershell -ExecutionPolicy Bypass -File benchmarks\run.ps1 -Reps 7
#
# Quote numbers only with machine, toolchain versions and raw spread.
#
# Each repetition runs every variant once (alternating forward and reverse
# order) and the harness prints the raw samples beside best/median/worst.
# Set VELA_SELF_BASE to another compiler binary to build the same two Vela
# sources with it and interleave those binaries as an optional before/after
# control.  The harness also needs VELA_LLVM/VELA_LLD (or the default sibling
# LLVM package) when building.

[CmdletBinding()]
param(
    [int] $Reps = 7,
    [switch] $SkipBuild
)

$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$vm = Join-Path $root 'build\vela.exe'
$harness = Join-Path $root 'benchmarks\run_bench.exe'
if (-not (Test-Path -LiteralPath $vm)) {
    Write-Host "benchmarks: no compiler at $vm - run tools\build.ps1 first"
    exit 1
}
$env:VELA_SELF = (Resolve-Path -LiteralPath $vm).Path
$llvmDir = if ($env:VELA_LLVM) { $env:VELA_LLVM } else {
    Join-Path (Split-Path -Parent $root) 'llvm\clang+llvm-23.1.1-x86_64-pc-windows-msvc'
}
if (Test-Path -LiteralPath (Join-Path $llvmDir 'bin\lld-link.exe')) {
    $env:VELA_LLVM = $llvmDir
    $env:VELA_LLD = Join-Path $llvmDir 'bin\lld-link.exe'
}

if (-not $SkipBuild) {
    Write-Host 'benchmarks: building the harness with the current compiler'
    & $vm build 'benchmarks\run_bench.vel'
    if ($LASTEXITCODE -ne 0) { Write-Host "benchmarks: could not build benchmarks\run_bench.vel (exit $LASTEXITCODE)"; exit 1 }
}
if (-not (Test-Path -LiteralPath $harness)) {
    Write-Host "benchmarks: harness missing at $harness"
    exit 1
}

# Metadata travels with every run so a pasted result is reproducible: machine,
# OS, toolchain paths/versions, compiler hashes, repository revision and the
# exact invocation.  Every probe is best-effort; a missing probe prints nothing
# rather than stopping the benchmark.
$cpu = ''
try { $cpu = (Get-ItemProperty -LiteralPath 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0' -ErrorAction Stop).ProcessorNameString.Trim() } catch { }
$os = [Environment]::OSVersion.VersionString
try {
    $cv = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion' -ErrorAction Stop
    $os = "$($cv.ProductName) $($cv.DisplayVersion) build $($cv.CurrentBuild).$($cv.UBR)"
} catch { }
$availGB = ''
try { $availGB = [math]::Round((Get-Counter '\Memory\Available MBytes' -ErrorAction Stop).CounterSamples[0].CookedValue / 1024.0, 1) } catch { }
$gitHead = ''
try {
    $head = (& git -C $root rev-parse HEAD 2>$null)
    if ($LASTEXITCODE -eq 0 -and $head) {
        $dirty = (& git -C $root status --porcelain 2>$null)
        $gitHead = "$head" + $(if ($dirty) { ' (dirty working tree)' } else { '' })
    }
} catch { }
$vmHash = ''
try { $vmHash = (Get-FileHash -LiteralPath $vm -Algorithm SHA256).Hash.ToLower() } catch { }
$lldVersion = ''
if ($env:VELA_LLD -and (Test-Path -LiteralPath $env:VELA_LLD)) {
    try { $lldVersion = (& $env:VELA_LLD --version 2>$null | Select-Object -First 1) } catch { }
}

Write-Host ("benchmarks: started {0}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz'))
if ($cpu -or $os) {
    Write-Host ("            host: {0}; {1} logical CPU(s); {2}" -f $cpu, [Environment]::ProcessorCount, $os)
}
if ($availGB -ne '') {
    Write-Host ("            memory: {0} GB available at start" -f $availGB)
}
if ($gitHead) { Write-Host ("            git: {0}" -f $gitHead) }
Write-Host ("            compiler: {0} sha256 {1}" -f $vm, $vmHash)
if ($env:VELA_SELF_BASE) {
    $baseHash = ''
    try { if (Test-Path -LiteralPath $env:VELA_SELF_BASE) { $baseHash = (Get-FileHash -LiteralPath $env:VELA_SELF_BASE -Algorithm SHA256).Hash.ToLower() } } catch { }
    Write-Host ("            baseline compiler: {0} sha256 {1}" -f $env:VELA_SELF_BASE, $baseHash)
}
if ($lldVersion) { Write-Host ("            LLVM lld: {0}" -f $lldVersion) }
if ($env:VELA_LLVM) { Write-Host ("            VELA_LLVM: {0}" -f $env:VELA_LLVM) }
Write-Host ("            command: benchmarks\run.ps1 -Reps {0}{1}" -f $Reps, $(if ($SkipBuild) { ' -SkipBuild' } else { '' }))

Write-Host "benchmarks: $Reps repetition(s) per variant"
& $harness $Reps
$code = $LASTEXITCODE
if ($code -ne 0) { Write-Host "benchmarks: harness exited $code"; exit $code }
Write-Host ''
Write-Host 'Record raw timings with CPU, OS, LLVM and optimisation level; do not claim a target without them.'
exit 0
