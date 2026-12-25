# benchmarks/analyze-results.ps1 - summarize a `benchmarks\run.ps1` output file.
#
#     powershell -ExecutionPolicy Bypass -File benchmarks\analyze-results.ps1 benchmarks\results\<file>.txt
#
# Reads the raw per-round samples the harness prints ("raw <variant>: ...") and
# prints, for every benchmark section: n, best, median, worst, q1, q3 (quantiles
# by linear interpolation on the sorted samples -- numpy's default), and paired
# per-round ratios for the comparisons the report makes.  The machine is shared,
# so a pair computed within one round is worth more than two medians taken
# minutes apart; the raw samples stay in the input file.
#
# Exit code 0 on success, 1 when the file has no raw samples (wrong file?).

[CmdletBinding()]
param([Parameter(Mandatory = $true, Position = 0)][string] $Path)

$ErrorActionPreference = 'Stop'
$inv = [System.Globalization.CultureInfo]::InvariantCulture

function Get-Quantile([double[]] $sorted, [double] $p) {
    if ($sorted.Count -eq 0) { return [double]::NaN }
    $pos = ($sorted.Count - 1) * $p
    $lo = [int][math]::Floor($pos)
    $hi = [int][math]::Ceiling($pos)
    if ($lo -eq $hi) { return $sorted[$lo] }
    return $sorted[$lo] + ($sorted[$hi] - $sorted[$lo]) * ($pos - $lo)
}

function Format-Sec([double] $v) { return $v.ToString('0.000000', $inv) }

# section -> variant -> samples (in round order; missing samples are $null)
$sections = [ordered]@{}
$section = ''
$order = @()
foreach ($line in [IO.File]::ReadAllLines($Path)) {
    if ($line -match '^---\s+(.+?)\s*$') {
        $section = $Matches[1]
        if (-not $sections.Contains($section)) { $sections[$section] = [ordered]@{} }
        continue
    }
    if ($line -match '^\s*raw\s+(.+?):\s+([0-9.eE+\-\s]+)$') {
        $name = $Matches[1].Trim()
        $vals = @()
        foreach ($tok in ($Matches[2] -split '\s+')) {
            if ($tok.Length -gt 0) { $vals += [double]::Parse($tok, $inv) }
        }
        if (-not $sections.Contains($section)) { $sections[$section] = [ordered]@{} }
        $sections[$section][$name] = $vals
    }
}

if ($sections.Count -eq 0) {
    Write-Host "analyze-results: no 'raw <variant>:' samples found in $Path"
    exit 1
}

foreach ($sec in $sections.Keys) {
    $variants = $sections[$sec]
    if ($variants.Count -eq 0) { continue }
    Write-Host ''
    Write-Host "== $sec =="
    Write-Host ('  {0,-30} {1,3} {2,10} {3,10} {4,10} {5,10} {6,10}' -f 'variant', 'n', 'best', 'median', 'worst', 'q1', 'q3')
    foreach ($name in $variants.Keys) {
        $s = [double[]]($variants[$name] | Where-Object { $_ -ne $null } | Sort-Object)
        $n = $s.Count
        if ($n -eq 0) { continue }
        Write-Host ('  {0,-30} {1,3} {2,10} {3,10} {4,10} {5,10} {6,10}' -f `
            $name, $n, (Format-Sec $s[0]), (Format-Sec (Get-Quantile $s 0.5)), (Format-Sec $s[$n - 1]), `
            (Format-Sec (Get-Quantile $s 0.25)), (Format-Sec (Get-Quantile $s 0.75)))
    }

    $names = @($variants.Keys)
    $pairs = @()
    switch -Wildcard ($sec) {
        'matmul*' {
            $pairs = @(
                @('C++ restrict / C++ serial', 'C++ restrict', 'C++ serial'),
                @('Vela baseline / C++ serial', 'Vela baseline serial', 'C++ serial'),
                @('Vela current / C++ serial', 'Vela current serial', 'C++ serial'),
                @('Vela current / Vela baseline', 'Vela current serial', 'Vela baseline serial')
            )
        }
        'sieve*' {
            $pairs = @(
                @('Vela baseline / C++ unchecked', 'Vela baseline checked ints', 'C++ unchecked ints'),
                @('Vela current / C++ unchecked', 'Vela current checked ints', 'C++ unchecked ints'),
                @('Vela current / Vela baseline', 'Vela current checked ints', 'Vela baseline checked ints')
            )
        }
    }
    $printed = $false
    foreach ($p in $pairs) {
        if (-not $variants.Contains($p[1]) -or -not $variants.Contains($p[2])) { continue }
        $a = $variants[$p[1]]; $b = $variants[$p[2]]
        $n = [math]::Min($a.Count, $b.Count)
        $r = @()
        for ($i = 0; $i -lt $n; $i++) {
            if ($a[$i] -gt 0 -and $b[$i] -gt 0) { $r += ($a[$i] / $b[$i]) }
        }
        if ($r.Count -eq 0) { continue }
        if (-not $printed) {
            Write-Host '  paired per-round ratios (a / b; >1 means a is slower, <1 means a is faster):'
            $printed = $true
        }
        $s = [double[]]($r | Sort-Object)
        $m = $s.Count
        Write-Host ('  {0,-30} median {1,8}  IQR {2} .. {3}  min..max {4} .. {5}' -f `
            $p[0], (Format-Sec (Get-Quantile $s 0.5)), (Format-Sec (Get-Quantile $s 0.25)), `
            (Format-Sec (Get-Quantile $s 0.75)), (Format-Sec $s[0]), (Format-Sec $s[$m - 1]))
    }
}
exit 0
