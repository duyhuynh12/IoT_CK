# Kiem tra ket noi ESP <-> MQTT <-> Django
# Chay: powershell -ExecutionPolicy Bypass -File scripts\check_esp_connection.ps1

Write-Host "`n=== KIEM TRA KET NOI ESP ===" -ForegroundColor Cyan

# 1. IP may tinh
Write-Host "`n[1] IP may tinh (gan vao MQTT_SERVER trong file .ino):" -ForegroundColor Yellow
Get-NetIPAddress -AddressFamily IPv4 |
    Where-Object { $_.InterfaceAlias -notmatch 'Loopback' -and $_.IPAddress -notmatch '^169\.' } |
    ForEach-Object { Write-Host "    $($_.IPAddress)  ($($_.InterfaceAlias))" -ForegroundColor Green }

# 2. Mosquitto port 1883
Write-Host "`n[2] Cong 1883 (MQTT) co dang lang nghe?" -ForegroundColor Yellow
$listen = Get-NetTCPConnection -LocalPort 1883 -State Listen -ErrorAction SilentlyContinue
if ($listen) {
    Write-Host "    CO - broker dang chay" -ForegroundColor Green
    $listen | ForEach-Object { Write-Host "    LocalAddress: $($_.LocalAddress)" }
    if ($listen.LocalAddress -contains '127.0.0.1' -and $listen.LocalAddress -notcontains '0.0.0.0') {
        Write-Host "    CANH BAO: Chi lang nghe 127.0.0.1 - ESP khong ket noi duoc!" -ForegroundColor Red
        Write-Host "    Chay lai: scripts\start_mosquitto.ps1 (config 0.0.0.0)" -ForegroundColor Red
    }
} else {
    Write-Host "    KHONG - chua co Mosquitto!" -ForegroundColor Red
    Write-Host "    Chay: scripts\start_mosquitto.ps1" -ForegroundColor Yellow
}

# 3. Django
Write-Host "`n[3] Cong 8000 (Django)?" -ForegroundColor Yellow
$django = Get-NetTCPConnection -LocalPort 8000 -State Listen -ErrorAction SilentlyContinue
if ($django) { Write-Host "    CO - mo http://127.0.0.1:8000" -ForegroundColor Green }
else { Write-Host "    KHONG - chay: python manage.py runserver 127.0.0.1:8000" -ForegroundColor Red }

# 4. Firewall goi y
Write-Host "`n[4] Neu ESP van khong ket noi, mo firewall port 1883 (Admin):" -ForegroundColor Yellow
Write-Host '    netsh advfirewall firewall add rule name="MQTT Mosquitto" dir=in action=allow protocol=TCP localport=1883' -ForegroundColor Gray

Write-Host "`n[5] Serial Monitor ESP (115200) phai hien: '>>> MQTT KET NOI THANH CONG <<<'" -ForegroundColor Yellow
Write-Host "    Neu loi -2: sai IP hoac Mosquitto chua mo cho mang WiFi`n" -ForegroundColor Yellow
