# tests/run.ps1 - build and run the Vela conformance suite.
#
#     .\tests\run.ps1                 run everything, including the IR fixpoint
#     .\tests\run.ps1 -Fast           skip the self-build fixpoint
#     .\tests\run.ps1 -Filter arrays  cases whose name matches
#     .\tests\run.ps1 -UpdateDigests  regenerate lexer/parser digest locks only
#
# The runner is written in Vela (tests/run_tests.vel). This script only prepares
# the absolute compiler path and scratch directory that the runner needs.

[CmdletBinding()]
param(
    [switch] $Fast,
    [switch] $UpdateDigests,
    [string] $Filter = '',
    [switch] $Quiet
)

$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$work = Join-Path $root 'tests\.work'
New-Item -ItemType Directory -Force -Path $work | Out-Null

$compiler = Join-Path $root 'build\vela.exe'
if (-not (Test-Path -LiteralPath $compiler)) {
    Write-Host 'tests: build/vela.exe is missing; run tools/build.ps1 first.'
    exit 1
}
$env:VELA_SELF = (Resolve-Path -LiteralPath $compiler).Path

$llvmDir = if ($env:VELA_LLVM) { $env:VELA_LLVM } else {
    Join-Path (Split-Path -Parent $root) 'llvm\clang+llvm-23.1.1-x86_64-pc-windows-msvc'
}
if (Test-Path -LiteralPath (Join-Path $llvmDir 'bin\lld-link.exe')) {
    $env:VELA_LLVM = $llvmDir
    $env:VELA_LLD = Join-Path $llvmDir 'bin\lld-link.exe'
}

function Quote-Arg([string] $a) {
    if ($a -match '[\s"]') { return '"' + ($a -replace '"', '\"') + '"' }
    return $a
}

function Invoke-WithLog([string] $name, [string] $exe, [string[]] $argv, [string] $log) {
    $argText = ($argv | ForEach-Object { Quote-Arg $_ }) -join ' '
    $bat = Join-Path $work ('_' + $name + '.bat')
    $body = "@echo off`r`n`"$exe`" $argText > `"$log`" 2>&1`r`nset RC=%ERRORLEVEL%`r`nexit /b %RC%`r`n"
    [IO.File]::WriteAllText($bat, $body, (New-Object System.Text.ASCIIEncoding))
    & cmd.exe /d /c "`"$bat`""
    return $LASTEXITCODE
}

$suite = Join-Path $root 'tests\run_tests.exe'
$buildLog = Join-Path $work 'build-tests.log'
$code = Invoke-WithLog 'build-tests' $compiler @('build', 'tests\run_tests.vel') $buildLog
if ($code -ne 0 -or -not (Test-Path -LiteralPath $suite)) {
    Write-Host 'tests: could not build tests/run_tests.vel'
    if (Test-Path -LiteralPath $buildLog) { Get-Content -LiteralPath $buildLog -Tail 25 }
    exit 1
}

if ($UpdateDigests) {
    $golden = Join-Path $root 'tests\golden'
    $backup = Join-Path $work 'golden-backup'
    if (Test-Path -LiteralPath $backup) { Remove-Item -LiteralPath $backup -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $backup | Out-Null
    Get-ChildItem -LiteralPath $golden -File | Where-Object { $_.Extension -in '.out', '.err' } |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $backup $_.Name) }
    $recordLog = Join-Path $work 'record-digests.log'
    $null = Invoke-WithLog 'record-digests' $suite @('record') $recordLog
    if (-not (Test-Path -LiteralPath (Join-Path $golden 'digests.txt'))) {
        Write-Host 'tests: digest record pass did not write tests/golden/digests.txt'
        if (Test-Path -LiteralPath $recordLog) { Get-Content -LiteralPath $recordLog -Tail 25 }
        exit 1
    }
    Get-ChildItem -LiteralPath $backup -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $golden $_.Name) -Force
    }
    if (-not $Quiet) { Write-Host 'tests: regenerated lexer/parser digests; .out/.err expectations preserved.' }
}

$argsForSuite = @()
if ($Filter) {
    $argsForSuite += $Filter
} elseif ($Fast) {
    $argsForSuite += 'fast'
} else {
    $argsForSuite += 'all'
}
$runLog = Join-Path $work 'last-run.log'
$code = Invoke-WithLog 'run-tests' $suite $argsForSuite $runLog
if (-not $Quiet -and (Test-Path -LiteralPath $runLog)) {
    Get-Content -LiteralPath $runLog | Select-Object -Last 12
}
if ($code -ne 0) {
    if (-not $Quiet -and (Test-Path -LiteralPath $runLog)) {
        Write-Host ''
        Write-Host '--- failures ---'
        Select-String -LiteralPath $runLog -Pattern '^\s*FAIL' | ForEach-Object { Write-Host $_.Line }
    }
    exit $code
}
exit 0
