# Khoi dong Mosquitto broker (Windows)
# Chay tu thu muc server:
#   powershell -ExecutionPolicy Bypass -File scripts\start_mosquitto.ps1

$serverDir = Split-Path $PSScriptRoot -Parent
$conf = Join-Path $serverDir "mosquitto\mosquitto.conf"
$dataDir = Join-Path $serverDir "mosquitto\mosquitto_data"

if (-not (Test-Path $dataDir)) {
    New-Item -ItemType Directory -Path $dataDir | Out-Null
}

$mosq = Get-Command mosquitto -ErrorAction SilentlyContinue
if (-not $mosq) {
    Write-Host ""
    Write-Host "Chua tim thay 'mosquitto' trong PATH." -ForegroundColor Yellow
    Write-Host ""
    Write-Host "Cai dat:" -ForegroundColor Cyan
    Write-Host "  1. Tai: https://mosquitto.org/download/"
    Write-Host "  2. Cai goi Windows 64-bit"
    Write-Host "  3. Them vao PATH: C:\Program Files\mosquitto"
    Write-Host ""
    Write-Host "Hoac (Admin): net start mosquitto" -ForegroundColor Green
    Write-Host ""
    exit 1
}

Write-Host "Config: $conf" -ForegroundColor Green
Write-Host "Broker: localhost:1883  (Ctrl+C de dung)" -ForegroundColor Green
& mosquitto -c $conf -v
