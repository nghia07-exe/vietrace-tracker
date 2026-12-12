param(
    [int]$Port = 8080
)

$ErrorActionPreference = "Stop"

$cf = Get-Command cloudflared -ErrorAction SilentlyContinue
if (-not $cf) {
    Write-Host "[INFO] cloudflared not found. Installing via winget (Cloudflare.cloudflared)..." -ForegroundColor Cyan
    winget install --id Cloudflare.cloudflared -e --accept-source-agreements --accept-package-agreements
    $cf = Get-Command cloudflared -ErrorAction SilentlyContinue
    if (-not $cf -and (Test-Path "C:\Program Files (x86)\cloudflared\cloudflared.exe")) {
        $cf = "C:\Program Files (x86)\cloudflared\cloudflared.exe"
    } elseif (-not $cf -and (Test-Path "C:\Program Files\cloudflared\cloudflared.exe")) {
        $cf = "C:\Program Files\cloudflared\cloudflared.exe"
    }
} else {
    $cf = $cf.Source
}

if (-not $cf) {
    Write-Host "[ERROR] Could not locate cloudflared executable. Please restart PowerShell and try again." -ForegroundColor Red
    exit 1
}

Write-Host "Starting HTTPS Quick Tunnel to http://127.0.0.1:$Port ..." -ForegroundColor Green
Write-Host "Open the generated https://...trycloudflare.com URL on Android/iOS (PWA GPS, OwnTracks, GPSLogger)." -ForegroundColor Cyan
& $cf tunnel --url "http://127.0.0.1:$Port"
