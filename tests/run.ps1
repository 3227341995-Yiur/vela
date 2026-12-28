# tests/run.ps1 - run the Vela conformance suite (tests/run_tests.vel).
#
# The orchestration moved into the Vela build driver: `build\build.exe
# -TestOnly` prepares the scratch directories, builds tests/run_tests.vel with
# build\vela.exe, maps the switches to the runner's mode, runs it and reports
# the failures.  This script only makes sure that driver exists and forwards
# the arguments unchanged:
#
#     .\tests\run.ps1                 full suite (with the self-build fixpoint)
#     .\tests\run.ps1 -Fast           skip the fixpoint
#     .\tests\run.ps1 -Filter arrays  cases whose name matches
#     .\tests\run.ps1 -UpdateDigests  regenerate lexer/parser digest locks only
#     .\tests\run.ps1 -Quiet
#
# If build\build.exe is missing, a full quiet build is run first.

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$driver = Join-Path $root 'build\build.exe'
if (-not (Test-Path -LiteralPath $driver)) {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\build.ps1') -Quiet
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
& $driver -TestOnly @args
exit $LASTEXITCODE
