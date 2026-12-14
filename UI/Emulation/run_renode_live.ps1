# Live run: Renode (USART1 -> TCP) + Python UI emulator in real time.
# Usage (from repository root):
#   powershell -NoProfile -ExecutionPolicy Bypass -File UI\Emulation\run_renode_live.ps1
#   powershell -NoProfile -ExecutionPolicy Bypass -File UI\Emulation\run_renode_live.ps1 -QuitAtEnd
#   powershell -NoProfile -ExecutionPolicy Bypass -File UI\Emulation\run_renode_live.ps1 -Headless
param(
    [string]$Resc = 'tools/renode/stm32f407_profile.resc',
    [string]$Tcp = '127.0.0.1:3456',
    [string]$PythonExe = '',
    [string]$RenodeExe = 'C:\Program Files\Renode\renode.exe',
    [string]$OutDir = 'UI\Emulation\out',
    [string]$Lang = 'ru',
    [double]$Speed = 1.0,
    [int]$Scale = 2,
    [int]$SnapshotEveryMs = 1000,
    [double]$ConnectTimeout = 60.0,
    [int]$TimeoutSec = 600,
    [switch]$Headless,
    [switch]$QuitAtEnd
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location $repo

if (-not $PythonExe) {
    $candidate = Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe'
    if (Test-Path -LiteralPath $candidate) { $PythonExe = $candidate } else { $PythonExe = 'python' }
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$logFile = Join-Path $OutDir 'live_commands.log'
$emuOut = Join-Path $OutDir 'emulator_stdout.log'
$emuErr = Join-Path $OutDir 'emulator_stderr.log'
$renodeOut = Join-Path $OutDir 'renode_stdout.log'
$renodeErr = Join-Path $OutDir 'renode_stderr.log'

Remove-Item -LiteralPath $logFile, $emuOut, $emuErr, $renodeOut, $renodeErr -ErrorAction SilentlyContinue

$speedText = $Speed.ToString([Globalization.CultureInfo]::InvariantCulture)
$timeoutText = $ConnectTimeout.ToString([Globalization.CultureInfo]::InvariantCulture)
$emuArgs = @(
    'UI\Emulation\emulator.py',
    '--source', 'tcp',
    '--input', $Tcp,
    '--lang', $Lang,
    '--speed', $speedText,
    '--scale', $Scale.ToString(),
    '--connect-timeout', $timeoutText,
    '--snapshot-dir', $OutDir,
    '--snapshot-every-ms', $SnapshotEveryMs.ToString(),
    '--log', $logFile
)
if ($Headless) { $emuArgs += '--headless' }
if ($QuitAtEnd) { $emuArgs += '--quit-at-end' }

Write-Output 'starting emulator...'
$emuProc = Start-Process -FilePath $PythonExe -ArgumentList $emuArgs `
    -WorkingDirectory $repo -PassThru `
    -RedirectStandardOutput $emuOut -RedirectStandardError $emuErr

Start-Sleep -Milliseconds 300

$rescPosix = $Resc -replace '\\', '/'
$renodeArgs = '--console -e "include @' + $rescPosix + '"'
Write-Output ('starting Renode: ' + $renodeArgs)
$renodeProc = Start-Process -FilePath $RenodeExe -ArgumentList $renodeArgs `
    -WorkingDirectory $repo -PassThru `
    -RedirectStandardOutput $renodeOut -RedirectStandardError $renodeErr

$emuTimer = [System.Diagnostics.Stopwatch]::StartNew()
if (-not $emuProc.WaitForExit($TimeoutSec * 1000)) {
    Write-Output 'emulator timeout, killing'
    try { $emuProc.Kill() } catch { }
}
$emuTimer.Stop()
# Renode may still be finishing after the emulator closes; give it time.
if (-not $renodeProc.WaitForExit($TimeoutSec * 1000)) {
    Write-Output 'Renode timeout, killing'
    try { $renodeProc.Kill() } catch { }
}

Write-Output ('emulator finished wall=' + [math]::Round($emuTimer.Elapsed.TotalSeconds, 1) + 's')
Write-Output ('renode finished')
$errLen = 0
if (Test-Path -LiteralPath $emuErr) { $errLen = (Get-Item -LiteralPath $emuErr).Length }
if ($errLen -gt 0) {
    Write-Output ('emulator stderr: ' + (Get-Content -LiteralPath $emuErr -Raw))
}
Write-Output ('out dir: ' + (Resolve-Path $OutDir).Path)
$logPath = Resolve-Path $logFile -ErrorAction SilentlyContinue
if ($logPath) { Write-Output ('log: ' + $logPath.Path) }
