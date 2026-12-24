# benchmarks/run.ps1 - build the Vela benchmark harness with the current compiler
# and run it against the C++ twins. Nothing is written to the source tree except
# the harness executable beside benchmarks/run_bench.vel (ignored by git).
#
#     powershell -ExecutionPolicy Bypass -File benchmarks\run.ps1 -Reps 7
#
# Quote numbers only with machine, toolchain versions and raw spread.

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
Write-Host "benchmarks: $Reps repetition(s) per variant"
& $harness $Reps
$code = $LASTEXITCODE
if ($code -ne 0) { Write-Host "benchmarks: harness exited $code"; exit $code }
Write-Host ''
Write-Host 'Record raw timings with CPU, OS, LLVM and optimisation level; do not claim a target without them.'
exit 0
