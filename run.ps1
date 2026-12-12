param(
    [switch]$Mock,
    [int]$Port = 8080,
    [int]$OcrPort = 9001,
    [string]$Model = ""
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path "build\vietrace_server.exe")) {
    Write-Host "Building C++ server..." -ForegroundColor Cyan
    mingw32-make server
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

Write-Host "Starting C++ HTTP Server on http://127.0.0.1:$Port ..." -ForegroundColor Green
Write-Host "Press Ctrl+C to stop both services." -ForegroundColor DarkGray

try {
    & ".\build\vietrace_server.exe" --port $Port --ocr-port $OcrPort
} finally {
    if ($worker -and -not $worker.HasExited) {
        Stop-Process -Id $worker.Id -Force -ErrorAction SilentlyContinue
    }
    Write-Host "Stopped all services." -ForegroundColor Cyan
}
