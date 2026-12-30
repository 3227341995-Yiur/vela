# tools/check-repository.ps1 - run the Vela repository check.
#
# The check itself (artifacts, size limit, required directories, untracked
# files, the missing seed) lives in tools/check-repository.vel and is written
# in Vela.  This wrapper only builds that tool with build\vela.exe and runs it:
#
#     powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1 [-MaxMB 5]
#
# If the compiler is not built yet, a full quiet build is run first.

param([int] $MaxMB = 5)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
# Compiler scratch goes under ignored build/tmp, never the system TEMP.
$buildDir = Join-Path $root 'build'
$tmp = Join-Path $buildDir 'tmp'
New-Item -ItemType Directory -Force -Path $buildDir, $tmp | Out-Null
$env:TEMP = $tmp
$env:TMP = $tmp
$vela = Join-Path $buildDir 'vela.exe'
if (-not (Test-Path -LiteralPath $vela)) {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\build.ps1') -Quiet
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
$out = Join-Path $root 'tools\check-repository.exe'
Remove-Item -LiteralPath $out -Force -ErrorAction SilentlyContinue
# The check tool is a shipped toolchain binary: compile it in the size tier.
$prevSizeOpt = $env:VELA_SIZE_OPT
if (-not $env:VELA_SIZE_OPT) { $env:VELA_SIZE_OPT = 'oz' }
& $vela build 'tools\check-repository.vel'
$checkRc = $LASTEXITCODE
if ($null -ne $prevSizeOpt) { $env:VELA_SIZE_OPT = $prevSizeOpt } else { Remove-Item Env:VELA_SIZE_OPT -ErrorAction SilentlyContinue }
if ($checkRc -ne 0 -or -not (Test-Path -LiteralPath $out)) {
    Write-Host 'check-repository: could not build tools/check-repository.vel'
    exit 1
}
$runner = Join-Path $root 'build\check-repository.exe'
Move-Item -LiteralPath $out -Destination $runner -Force
& $runner -MaxMB $MaxMB
exit $LASTEXITCODE
