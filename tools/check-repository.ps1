# tools/check-repository.ps1 - repository hygiene gate.
#
#     powershell -ExecutionPolicy Bypass -File tools/check-repository.ps1
#
# Fails when tracked source contains a binary/build artifact or a file larger than
# MaxMB, when an unignored untracked file exceeds the limit, or when one of the
# removed non-language directories sneaks back in.
#
# The single tracked binary exception is the bootstrap seed
# `compiler/bootstrap/vela-seed.exe.gz`: a Vela compiler executable built by the
# repository's own LLVM backend from Vela sources, compressed and only inflated
# into build/vela.exe by tools/build.ps1.  It is a native compiler binary, not
# generated C or a C code generator, and it is the one cold-start asset a clean
# checkout needs.  It is still subject to the MaxMB size limit.

param([int] $MaxMB = 5)

$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$limit = [int64] $MaxMB * 1MB
$bad = New-Object System.Collections.Generic.List[string]

$tracked = @(& git ls-files)
if ($LASTEXITCODE -ne 0) { Write-Host 'check-repository: not a git checkout'; exit 2 }

$bootstrapAssets = @('compiler/bootstrap/vela-seed.exe.gz')
foreach ($asset in $bootstrapAssets) {
    if ($tracked -notcontains $asset) { $bad.Add("missing the native bootstrap seed asset: $asset") }
}

$trackedArtifact = $tracked | Where-Object {
    ($bootstrapAssets -notcontains $_) -and (
        $_ -match '\.(exe|dll|obj|o|lib|pdb|ilk|exp)$' -or
        $_ -match '^(build|tests/\.work)/' -or
        $_ -match '^(idea-plugin|ide-demo|gui)/' -or
        $_ -match '^stdlib/' -or
        $_ -match '^library/std/src/[^/]+\.vel$' -or
        ($_ -match '^library/' -and $_ -match '/examples/')
    )
}
foreach ($p in $trackedArtifact) { $bad.Add("tracked build/non-language artifact: $p") }

$requiredDirs = @('compiler/src', 'library/std/src', 'runtime', 'tests', 'examples', 'benches', 'tools', 'docs')
foreach ($d in $requiredDirs) {
    if (-not (Test-Path -LiteralPath (Join-Path $root $d) -PathType Container)) {
        $bad.Add("missing required source directory: $d/")
    }
}

# The benchmark directory was renamed to the Rust/Cargo name `benches/`; a
# top-level `benchmarks/` directory is not kept as a compatibility alias.
if (Test-Path -LiteralPath (Join-Path $root 'benchmarks')) {
    $bad.Add('legacy top-level directory benchmarks/ must not exist (renamed to benches/)')
}

foreach ($rel in $tracked) {
    $full = Join-Path $root $rel
    if (Test-Path -LiteralPath $full -PathType Leaf) {
        $len = (Get-Item -LiteralPath $full).Length
        if ($len -gt $limit) { $bad.Add(("{0:N0} B tracked file over limit: {1}" -f $len, $rel)) }
    }
}

$untracked = @(& git status --porcelain --untracked-files=all 2>$null | Where-Object { $_ -match '^\?\? ' })
foreach ($line in $untracked) {
    $rel = $line.Substring(3).Trim('"')
    $full = Join-Path $root $rel
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
    if ((Get-Item -LiteralPath $full).Length -le $limit) { continue }
    & git check-ignore -q -- $rel 2>$null
    if ($LASTEXITCODE -ne 0) { $bad.Add("untracked unignored file over limit: $rel") }
}

if ($bad.Count -gt 0) {
    $bad | ForEach-Object { Write-Host ("FAIL  " + $_) }
    Write-Host 'RESULT: fail'
    exit 1
}
Write-Host ("check-repository: {0} tracked files, limit {1} MB, no generated or non-language artifacts" -f $tracked.Count, $MaxMB)
Write-Host 'RESULT: ok'
exit 0
