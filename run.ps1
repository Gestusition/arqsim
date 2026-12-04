<#
.SYNOPSIS
  Builds arqsim, runs the tests, compares two protocols over a real image
  between separate UDP processes, and runs the selected preset and conclusion.

.DESCRIPTION
  Packet loss can be configured in two ways:
    1) In code: edit `kPacketLoss` in `src/config.hpp` and run `.\run`
    2) From terminal: pass `-Loss 0.10`, `-Loss 10%`, or `-Loss 10`

  The default `quick` preset targets under 1.5 minutes on the demo settings.
  Larger presets selected with `-Preset <name>` can take longer.
  A successful run opens the HTML report in the default browser. Use -NoOpen
  for unattended runs.

.EXAMPLE
  .\run                                       # default: build + tests + 2-server image compare + preset 'quick' (<1.5 min)
  .\run -Loss 10%                             # override packet loss from terminal
  .\run -Loss 0.15 -Proto1 sw -Proto2 sr      # custom loss and protocol pair
  .\run -Preset protocols                     # run a different built-in preset
  .\run -NoSweep                              # skip preset sweep (only build + tests + 2-server visual compare)
  .\run -NoOpen                               # save the HTML report without opening it
#>
[CmdletBinding()]
param(
    [string]$Loss = '',
    [string]$Proto1 = '',
    [string]$Proto2 = '',
    [int]$Win = 0,
    [double]$Rtt = 0,
    [string]$Image = '',
    [string]$Preset = 'quick',
    [switch]$Open = $true,
    [switch]$NoOpen,
    [switch]$Quick,
    [switch]$NoSweep,
    [switch]$FullSweep,
    [int]$Jobs = 0
)

$ErrorActionPreference = 'Stop'

# PowerShell 7 on Linux/macOS: hand over to the POSIX script, which knows those platforms.
if ($PSVersionTable.PSEdition -eq 'Core' -and -not $IsWindows) {
    $fwd = @()
    if ($Loss) { $fwd += '--loss', $Loss }
    if ($Proto1) { $fwd += '--proto1', $Proto1 }
    if ($Proto2) { $fwd += '--proto2', $Proto2 }
    if ($Win -gt 0) { $fwd += '--win', "$Win" }
    if ($Rtt -gt 0) { $fwd += '--rtt', "$Rtt" }
    if ($Image) { $fwd += '--input', $Image }
    if ($NoOpen -or -not $Open) { $fwd += '--no-open' }
    if ($Preset -and $Preset -ne 'quick') { $fwd += '--preset', $Preset }
    if ($Quick) { $fwd += '--quick' }
    if ($NoSweep) { $fwd += '--no-sweep' }
    if ($FullSweep) { $fwd += '--preset', 'all' }
    if ($Jobs -gt 0) { $fwd += '--jobs', "$Jobs" }
    & sh (Join-Path $PSScriptRoot 'run') @fwd
    exit $LASTEXITCODE
}

if ($FullSweep) { $Preset = 'all' }
elseif ($Quick) { $Preset = 'quick' }

$root  = $PSScriptRoot
$build = Join-Path $root 'build'
$out   = Join-Path $root 'out'
$exe   = Join-Path $build 'arqsim.exe'
$tests = Join-Path $build 'arqsim_tests.exe'
$t0    = Get-Date
$step  = 0
$failures = New-Object System.Collections.Generic.List[string]

function Write-Step([string]$title) {
    $script:step++
    $line = '=' * 100
    Write-Host ''
    Write-Host $line -ForegroundColor Cyan
    Write-Host (" [{0}] {1}" -f $script:step, $title) -ForegroundColor Cyan
    Write-Host $line -ForegroundColor Cyan
}

function Invoke-Arq([string]$label, [string[]]$arguments) {
    Write-Host ''
    Write-Host ("  > arqsim " + ($arguments -join ' ')) -ForegroundColor Yellow
    Push-Location $root
    try {
        & $exe @arguments
        if ($LASTEXITCODE -ne 0) {
            Write-Host "  !! '$label' exited with code $LASTEXITCODE" -ForegroundColor Red
            $script:failures.Add($label)
        }
    } finally {
        Pop-Location
    }
}

# Make the MSYS2 UCRT64 toolchain visible if it is installed but not on PATH.
if (-not (Get-Command cmake -ErrorAction SilentlyContinue) -and (Test-Path 'C:\msys64\ucrt64\bin')) {
    $env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH
}

# ------------------------------------------------------------------ build
Write-Step 'Build (CMake, Release)'
if (-not (Test-Path (Join-Path $build 'CMakeCache.txt'))) {
    $gen = if (Get-Command ninja -ErrorAction SilentlyContinue) { @('-G', 'Ninja') } else { @() }
    cmake -S $root -B $build @gen -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
}
cmake --build $build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
if (-not (Test-Path $exe) -and (Test-Path (Join-Path $build 'Release\arqsim.exe'))) {
    $exe   = Join-Path $build 'Release\arqsim.exe'
    $tests = Join-Path $build 'Release\arqsim_tests.exe'
}
& $exe version

# ------------------------------------------------------------------ tests
Write-Step 'Unit + end-to-end tests'
& $tests
if ($LASTEXITCODE -ne 0) { $failures.Add('tests') } else { Write-Host '  all tests passed' -ForegroundColor Green }

New-Item -ItemType Directory -Force -Path $out | Out-Null

# ------------------------------------- 2-protocol visual image comparison
Write-Step 'Two-Process UDP Image Comparison (1 transfer per protocol)'
$cmpOut = Join-Path $out 'comparison'
$cmpArgs = @('compare', '--out', $cmpOut, '--max-time', '25')
if ($Loss)      { $cmpArgs += @('--loss', $Loss) }
if ($Proto1)    { $cmpArgs += @('--proto1', $Proto1) }
if ($Proto2)    { $cmpArgs += @('--proto2', $Proto2) }
if ($Win -gt 0) { $cmpArgs += @('--win', "$Win") }
if ($Rtt -gt 0) { $cmpArgs += @('--rtt', "$Rtt") }
if ($Image)     { $cmpArgs += @('--input', $Image) }
Invoke-Arq 'compare' $cmpArgs

$reportHtml = Join-Path $cmpOut 'report.html'

# ------------------------------------- ready preset sweep + conclusion
if (-not $NoSweep) {
    $presetOut = Join-Path $out $Preset
    $sweepArgs = @('sweep', '--preset', $Preset, '--out', $presetOut)
    if ($Jobs -gt 0) { $sweepArgs += @('--jobs', "$Jobs") }
    if ($Preset -ceq 'quick' -and $Loss) { $sweepArgs += @('--loss', $Loss) }
    Write-Step ("Ready preset sweep: '{0}'" -f $Preset)
    Invoke-Arq ("sweep $Preset") $sweepArgs

    Write-Step 'Conclusion'
    Invoke-Arq 'conclude' @('conclude', $presetOut)
}

# ------------------------------------------------------------------ summary
Write-Step 'Summary'
$elapsed = (Get-Date) - $t0
Write-Host ("  total time      {0:mm\:ss}" -f $elapsed)
Write-Host  "  visual report   $reportHtml"
Write-Host  "  output folder   $out"
Get-ChildItem $out -Recurse -File -Include *.html, *.csv, *.svg | ForEach-Object {
    Write-Host ("    {0}" -f $_.FullName.Substring($out.Length + 1))
}
if ($failures.Count -eq 0) {
    Write-Host '  status          ALL STEPS SUCCEEDED' -ForegroundColor Green
    if ($Open -and -not $NoOpen -and (Test-Path -LiteralPath $reportHtml -PathType Leaf)) {
        try {
            Start-Process -FilePath $reportHtml
        } catch {
            Write-Warning "Could not open the report in the default browser. Open $reportHtml manually."
        }
    }
} else {
    Write-Host ('  status          FAILED: ' + ($failures -join ', ')) -ForegroundColor Red
    exit 1
}
