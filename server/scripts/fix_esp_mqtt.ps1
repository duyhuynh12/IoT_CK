# Sua loi ESP khong ket noi MQTT (chay PowerShell ADMIN)
# powershell -ExecutionPolicy Bypass -File scripts\fix_esp_mqtt.ps1

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Write-Host "CANH BAO: Nen chay PowerShell 'Run as Administrator' de mo firewall" -ForegroundColor Yellow
}

Write-Host "`n=== SUA KET NOI ESP -> MQTT ===" -ForegroundColor Cyan

# IP may tinh
Write-Host "`nIP may tinh (ghi vao MQTT_SERVER trong file .ino):" -ForegroundColor Yellow
$ips = Get-NetIPAddress -AddressFamily IPv4 |
    Where-Object { $_.IPAddress -notmatch '^127\.' -and $_.IPAddress -notmatch '^169\.' }
$ips | ForEach-Object { Write-Host "  $($_.IPAddress)" -ForegroundColor Green }

# Mo firewall
Write-Host "`nMo firewall port 1883..." -ForegroundColor Yellow
netsh advfirewall firewall delete rule name="MQTT Mosquitto ESP" 2>$null | Out-Null
netsh advfirewall firewall add rule name="MQTT Mosquitto ESP" dir=in action=allow protocol=TCP localport=1883 | Out-Null
Write-Host "  Da them rule firewall" -ForegroundColor Green

# Kiem tra port
Write-Host "`nCong 1883 dang lang nghe:" -ForegroundColor Yellow
netstat -an | findstr ":1883.*LISTEN"

$onlyLocal = (netstat -an | findstr "127.0.0.1:1883.*LISTEN") -and -not (netstat -an | findstr "0.0.0.0:1883.*LISTEN")
if ($onlyLocal) {
    Write-Host "`nLOI: Chi co 127.0.0.1:1883 - ESP KHONG ket noi duoc!" -ForegroundColor Red
    Write-Host "Dung lenh sau de chay Mosquitto mo cho WiFi:" -ForegroundColor Yellow
    Write-Host "  cd D:\vdkck\server" -ForegroundColor White
    Write-Host "  powershell -ExecutionPolicy Bypass -File scripts\start_mosquitto.ps1" -ForegroundColor White
    Write-Host "(Dong terminal dang chay 'net start mosquitto' truoc)" -ForegroundColor Yellow
} else {
    Write-Host "`nBroker co the nhan ket noi tu ESP." -ForegroundColor Green
}

Write-Host "`nKiem tra ESP (Serial Monitor 115200):" -ForegroundColor Yellow
Write-Host "  >>> MQTT KET NOI THANH CONG <<<" -ForegroundColor Green
Write-Host "  Neu MQTT LOI (-2): sai IP hoac broker chua mo mang`n" -ForegroundColor Red
