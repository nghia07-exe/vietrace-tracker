param(
    [switch]$Mock,
    [int]$Port = 8080,
    [int]$OcrPort = 9001,
    [string]$Model = ""
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Path $PSScriptRoot -Parent
Push-Location $repoRoot
$worker = $null

try {
Write-Host "Ensuring C++ server is up to date..." -ForegroundColor Cyan
mingw32-make server
if ($LASTEXITCODE -ne 0) {
    Write-Host "[ERROR] Failed to build build/vietrace_server.exe. If an older instance is still running, stop it (Ctrl+C) and retry." -ForegroundColor Red
    exit 1
}

$workerArgs = @("worker/ocr_worker.py", "--port", "$OcrPort")
if ($Model) {
    $workerArgs += @("--model", "$Model")
}
if ($Mock) {
    $workerArgs += "--mock"
} elseif (-not $env:GEMINI_API_KEY) {
    Write-Host "[WARN] GEMINI_API_KEY is not set. Starting OCR worker in --mock mode." -ForegroundColor Yellow
    Write-Host "       Set `$env:GEMINI_API_KEY = 'your-key' to use real Gemini Flash OCR." -ForegroundColor Yellow
    $workerArgs += "--mock"
}

$pythonExe = if (Test-Path ".venv\Scripts\python.exe") { ".venv\Scripts\python.exe" } else { "python" }

Write-Host "Starting Python OCR Worker on port $OcrPort..." -ForegroundColor Cyan
$worker = Start-Process $pythonExe -ArgumentList $workerArgs -PassThru -NoNewWindow

Start-Sleep -Milliseconds 600

$lanIp = (Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -ne "127.0.0.1" -and $_.IPAddress -notlike "169.254.*" -and $_.PrefixOrigin -ne "WellKnown" } |
    Select-Object -First 1 -ExpandProperty IPAddress)

Write-Host "Starting C++ HTTP Server:" -ForegroundColor Green
Write-Host "  PC Dashboard : http://127.0.0.1:$Port" -ForegroundColor Green
if ($lanIp) {
    Write-Host "  LAN Mobile   : http://${lanIp}:$Port  (for phone GPS, use .\scripts\tunnel.ps1 or GitHub Pages HTTPS)" -ForegroundColor Cyan
}
Write-Host "Press Ctrl+C to stop both services." -ForegroundColor DarkGray

& ".\build\vietrace_server.exe" --host 0.0.0.0 --port $Port --ocr-port $OcrPort
} finally {
    if ($worker -and -not $worker.HasExited) {
        Stop-Process -Id $worker.Id -Force -ErrorAction SilentlyContinue
    }
    Pop-Location
    Write-Host "Stopped all services." -ForegroundColor Cyan
}
