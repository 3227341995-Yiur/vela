# tools/build.ps1 - stage0 launcher for the Vela-native build driver.
#
# The build itself (everything this script used to do) lives in
# tools/build.vel, compiled to build/build.exe.  This launcher only does what
# a cold checkout needs before any Vela code can run:
#
#   1. copy LLVM-C.dll beside the compiler (the seed loads libLLVM at run
#      time), and inflate the single checked-in bootstrap seed into
#      build/vela.exe (gzip is the one thing Vela has no primitive for;
#      tools/seed.ps1 is that codec);
#   2. compile tools/build.vel with that seed -> build/build.exe;
#   3. run build/build.exe with the caller's arguments.
#
#     .\tools\build.ps1 [-Tests] [-Quiet] [-RegenerateSeed] [-Filter text] ...
#
# Arguments are passed through unchanged; `build\build.exe -Help` lists them.
# To run the test suite against an existing build without rebuilding:
# `.\build\build.exe -TestOnly` (tests/run.ps1 does that).

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$buildDir = Join-Path $root 'build'
$tmp = Join-Path $buildDir 'tmp'
New-Item -ItemType Directory -Force -Path $buildDir, $tmp | Out-Null
$env:TEMP = $tmp
$env:TMP = $tmp

$seed = Join-Path $root 'compiler\bootstrap\vela-seed.exe.gz'
$vela = Join-Path $buildDir 'vela.exe'
if (-not (Test-Path -LiteralPath $seed)) { Write-Host 'tools/build.ps1: compiler/bootstrap/vela-seed.exe.gz is missing.'; exit 1 }
$llvmDir = if ($env:VELA_LLVM) { $env:VELA_LLVM } else { Join-Path (Split-Path -Parent $root) 'llvm\clang+llvm-23.1.1-x86_64-pc-windows-msvc' }
$llvmDll = Join-Path $llvmDir 'bin\LLVM-C.dll'
if (-not (Test-Path -LiteralPath $llvmDll)) { Write-Host "tools/build.ps1: LLVM-C.dll not found under $llvmDir; set VELA_LLVM or run tools\fetch-llvm.ps1."; exit 1 }
Copy-Item -LiteralPath $llvmDll -Destination (Join-Path $buildDir 'LLVM-C.dll') -Force
# The compiler finds its linker next to itself or through VELA_LLD/VELA_LLVM;
# hand both down so a VELA_LLVM that points somewhere else works end to end.
$llvmLld = Join-Path $llvmDir 'bin\lld-link.exe'
if (-not $env:VELA_LLVM) { $env:VELA_LLVM = $llvmDir }
if (-not $env:VELA_LLD -and (Test-Path -LiteralPath $llvmLld)) { $env:VELA_LLD = $llvmLld }
Remove-Item -LiteralPath $vela -Force -ErrorAction SilentlyContinue
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\seed.ps1') inflate $seed $vela
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $vela)) { Write-Host 'tools/build.ps1: could not inflate the bootstrap seed.'; exit 1 }

$built = Join-Path $root 'tools\build.exe'
Remove-Item -LiteralPath $built -Force -ErrorAction SilentlyContinue
# tools/build.exe is a shipped toolchain binary: compile it in the compiler's
# size tier (default oz); `vela build` of an ordinary program stays default<O2>.
$prevSizeOpt = $env:VELA_SIZE_OPT
if (-not $env:VELA_SIZE_OPT) { $env:VELA_SIZE_OPT = 'oz' }
& $vela build 'tools\build.vel'
$buildRc = $LASTEXITCODE
if ($null -ne $prevSizeOpt) { $env:VELA_SIZE_OPT = $prevSizeOpt } else { Remove-Item Env:VELA_SIZE_OPT -ErrorAction SilentlyContinue }
if ($buildRc -ne 0 -or -not (Test-Path -LiteralPath $built)) { Write-Host 'tools/build.ps1: could not build tools/build.vel.'; exit 1 }
$driver = Join-Path $buildDir 'build.exe'
Move-Item -LiteralPath $built -Destination $driver -Force
& $driver @args
exit $LASTEXITCODE
