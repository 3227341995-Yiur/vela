# tools/seed.ps1 - gzip codec for the single prebuilt bootstrap asset.
#
# Vela has no gzip codec and Windows ships no gzip.exe, so this is the one
# place that talks to .NET's GZipStream.  It is a codec, not build logic: the
# build driver (tools/build.vel) decides what is inflated and when a seed is
# re-packed, and calls this script for the two conversions.
#
#     tools\seed.ps1 inflate compiler\bootstrap\vela-seed.exe.gz build\vela.exe
#     tools\seed.ps1 pack    build\vela.exe compiler\bootstrap\vela-seed.exe.gz
#
# `pack` writes a deterministic gzip stream for a given input (GZipStream
# writes a fixed header with no timestamp), which is what makes
# `-RegenerateSeed` reproducible.

param(
    [Parameter(Mandatory = $true)][ValidateSet('inflate', 'pack')][string] $Mode,
    [Parameter(Mandatory = $true)][string] $In,
    [Parameter(Mandatory = $true)][string] $Out
)

$ErrorActionPreference = 'Stop'
$dir = Split-Path -Parent $Out
if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
$level = if ($Mode -eq 'pack') { [IO.Compression.CompressionLevel]::Optimal } else { [IO.Compression.CompressionMode]::Decompress }
$src = [IO.File]::OpenRead($In)
try {
    $dst = [IO.File]::Create($Out)
    try {
        if ($Mode -eq 'pack') {
            $gz = New-Object IO.Compression.GZipStream($dst, $level)
        } else {
            $gz = New-Object IO.Compression.GZipStream($src, $level)
        }
        try {
            if ($Mode -eq 'pack') { $src.CopyTo($gz) } else { $gz.CopyTo($dst) }
        } finally { $gz.Dispose() }
    } finally { $dst.Dispose() }
} finally { $src.Dispose() }
