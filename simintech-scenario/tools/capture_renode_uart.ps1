# Launch Renode and record the UART TCP stream (port 3456) into a file.
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File simintech-scenario\tools\capture_renode_uart.ps1 <resc> <out.log> [timeout_s]
# Run from the repository root (the .resc uses relative paths).
param(
    [Parameter(Mandatory = $true)][string]$Resc,
    [Parameter(Mandatory = $true)][string]$OutFile,
    [int]$TimeoutSec = 240
)

$ErrorActionPreference = 'Stop'

$repo = (Get-Location).Path
$renode = 'C:\Program Files\Renode\renode.exe'

Remove-Item -LiteralPath $OutFile -ErrorAction SilentlyContinue
Remove-Item -LiteralPath "$env:TEMP\oa_renode_stdout.log" -ErrorAction SilentlyContinue
Remove-Item -LiteralPath "$env:TEMP\oa_renode_stderr.log" -ErrorAction SilentlyContinue

$rescPosix = $Resc -replace '\\', '/'
$arguments = '--console -e "include @' + $rescPosix + '"'

$process = Start-Process -FilePath $renode -ArgumentList $arguments -PassThru `
    -RedirectStandardOutput "$env:TEMP\oa_renode_stdout.log" `
    -RedirectStandardError "$env:TEMP\oa_renode_stderr.log" `
    -WorkingDirectory $repo

$client = $null
for ($i = 0; $i -lt 60; $i++) {
    try {
        $client = New-Object System.Net.Sockets.TcpClient('127.0.0.1', 3456)
        break
    } catch {
        Start-Sleep -Milliseconds 500
    }
}

if ($null -eq $client) {
    Write-Output 'NO_SOCKET'
    if (-not $process.HasExited) { $process.Kill() }
    exit 1
}

$stream = $client.GetStream()
$file = [System.IO.File]::Create($OutFile)
$buffer = New-Object byte[] 8192
$watch = [System.Diagnostics.Stopwatch]::StartNew()

while ($watch.Elapsed.TotalSeconds -lt $TimeoutSec) {
    if ($stream.DataAvailable) {
        $n = $stream.Read($buffer, 0, $buffer.Length)
        if ($n -gt 0) { $file.Write($buffer, 0, $n) }
    } else {
        Start-Sleep -Milliseconds 100
    }

    if ($process.HasExited) {
        Start-Sleep -Milliseconds 700
        while ($stream.DataAvailable) {
            $n = $stream.Read($buffer, 0, $buffer.Length)
            if ($n -gt 0) { $file.Write($buffer, 0, $n) }
        }
        break
    }
}

$file.Close()
$client.Close()

if (-not $process.HasExited) { $process.Kill() }

Write-Output ('BYTES=' + (Get-Item -LiteralPath $OutFile).Length)
