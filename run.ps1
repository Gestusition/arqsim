<#
.SYNOPSIS
  One-command runner: builds arqsim, runs all tests, demonstrates two separate
  UDP server processes transferring a real image, generates the 2-protocol visual
  HTML comparison, and runs the ready preset sweep + conclusion (~40-60s total).

.DESCRIPTION
  Packet loss can be configured in two ways:
    1) In code: edit `kPacketLoss` in `src/config.hpp` and run `.\run`
    2) From terminal: pass `-Loss 0.10` or `-Loss 10%`

  By default, the ready preset `quick` runs automatically so everything completes
  in under 1.5 minutes. You can choose another preset with `-Preset <name>`.

.EXAMPLE
  .\run                                       # default: build + tests + 2-server image compare + preset 'quick' (<1.5 min)
  .\run -Loss 10%                             # override packet loss from terminal
  .\run -Loss 0.15 -Proto1 sw -Proto2 sr      # custom loss and protocol pair
  .\run -Preset protocols                     # run a different built-in preset
  .\run -NoSweep                              # skip preset sweep (only build + tests + 2-server visual compare)
  .\run -Open                                 # also open out\comparison\report.html in browser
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
    [switch]$Open,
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

# ------------------------------------------------ two-server real-image demo
$cmpOut    = Join-Path $out 'comparison'
$twoSrvRx  = Join-Path $out 'server2_received.avif'
$twoSrvLog = Join-Path $out 'server2.log'
$imgArg    = if ($Image) { $Image } else { Join-Path $root 'assets\NationalGeographic_2572187_16x9.avif' }

Write-Step 'Two separate server processes over UDP: Server 1 (Sender) -> Server 2 (Receiver)'
$recvArgs = @('server-recv', '--proto', $(if ($Proto2) { $Proto2 } else { 'gbn' }), '--idle', '30', '--out', "`"$twoSrvRx`"")
$sendArgs = @('server-send', '--proto', $(if ($Proto2) { $Proto2 } else { 'gbn' }), '--input', $imgArg)
if ($Loss)      { $recvArgs += @('--loss', $Loss) }
if ($Win -gt 0) { $recvArgs += @('--win', "$Win"); $sendArgs += @('--win', "$Win") }
if ($Rtt -gt 0) { $recvArgs += @('--rtt', "$Rtt"); $sendArgs += @('--rtt', "$Rtt") }

Write-Host ("  Server 2 (background): arqsim " + ($recvArgs -join ' ')) -ForegroundColor DarkCyan
$s2 = Start-Process -FilePath $exe -ArgumentList $recvArgs -WorkingDirectory $root `
        -RedirectStandardOutput $twoSrvLog -NoNewWindow -PassThru
Start-Sleep -Milliseconds 600
Write-Host ("  Server 1 (foreground): arqsim " + ($sendArgs -join ' ')) -ForegroundColor Yellow
Push-Location $root
try {
    $s1Out = & $exe @sendArgs
    if ($LASTEXITCODE -ne 0) { $failures.Add('2-server sender') }
} finally {
    Pop-Location
}
$s1Out | ForEach-Object { "  $_" }
if (-not $s2.WaitForExit(30000)) { Stop-Process -Id $s2.Id -Force; $failures.Add('2-server receiver') }
Start-Sleep -Milliseconds 150
Write-Host '  --- Server 2 output ---'
Get-Content $twoSrvLog | ForEach-Object { "  $_" }
$s1Sha = ($s1Out | Select-String '^server-send.*sha256 (\S+)').Matches.Groups[1].Value
$s2Sha = (Get-Content $twoSrvLog | Select-String '^server-recv.*sha256 (\S+)').Matches.Groups[1].Value
if ($s1Sha -and $s1Sha -eq $s2Sha) {
    Write-Host '  SHA-256 match: Server 2 received the exact original image' -ForegroundColor Green
} else {
    Write-Host "  SHA-256 mismatch: sent $s1Sha, received $s2Sha" -ForegroundColor Red
    $failures.Add('2-server SHA-256')
}

# ------------------------------------- 2-protocol visual image comparison
Write-Step 'Two-Protocol Visual Comparison over Real Image (1 run per protocol)'
$cmpArgs = @('compare', '--out', $cmpOut)
if ($Loss)      { $cmpArgs += @('--loss', $Loss) }
if ($Proto1)    { $cmpArgs += @('--proto1', $Proto1) }
if ($Proto2)    { $cmpArgs += @('--proto2', $Proto2) }
if ($Win -gt 0) { $cmpArgs += @('--win', "$Win") }
if ($Rtt -gt 0) { $cmpArgs += @('--rtt', "$Rtt") }
if ($Image)     { $cmpArgs += @('--input', $Image) }
Invoke-Arq 'compare' $cmpArgs

$reportHtml = Join-Path $cmpOut 'report.html'
if ($Open -and (Test-Path $reportHtml)) {
    Start-Process $reportHtml
}

# ------------------------------------- ready preset sweep + conclusion
if (-not $NoSweep) {
    $jobArgs   = if ($Jobs -gt 0) { @('--jobs', "$Jobs") } else { @() }
    $presetOut = Join-Path $out $Preset
    Write-Step ("Ready preset sweep: '{0}'" -f $Preset)
    Invoke-Arq ("sweep $Preset") (@('sweep', '--preset', $Preset, '--out', $presetOut) + $jobArgs)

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
} else {
    Write-Host ('  status          FAILED: ' + ($failures -join ', ')) -ForegroundColor Red
    exit 1
}
