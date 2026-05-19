# Hệ thống Năng lượng Mặt trời Thông minh

Mô hình theo dõi mặt trời 2 trục (4 LDR), cảm biến mưa, điều khiển từ xa qua **MQTT**, server **Django + SQLite**, giao diện giám sát real-time.

## Sơ đồ kết nối (ESP8266 NodeMCU)

| Thành phần | Chân |
|------------|------|
| PCF8591 SDA / SCL | D2 / D1 |
| LDR TL, TR, BL, BR | AIN0–AIN3 |
| Servo ngang (azimuth) | D5 (GPIO14) |
| Servo dọc (elevation) | D6 (GPIO12) |
| Mưa DO / AO | D3 / D4 |

## Logic điều khiển

- **4 LDR**: trái/phải → góc ngang; trên/dưới → góc dọc (mặt trời lệch Đông Nam, Đông Bắc…).
- **Mưa + sáng** (tổng ánh sáng > ngưỡng): vẫn hướng mặt trời, **nghiêng 30°** (elevation).
- **Mưa + tối**: cả hai servo về **0°** (nằm ngang).
- **MQTT**: telemetry 2s/lần; nhận lệnh `auto` / `manual` + góc từ web.

## Cài đặt

### 1. Mosquitto MQTT (bắt buộc)

Lỗi `WinError 10061` = **chưa có broker MQTT** đang chạy.

**Cài Mosquitto (Windows):**
1. Tải: https://mosquitto.org/download/ → **mosquitto-x.x-install-windows-x64.exe**
2. Cài xong, tick **Add to PATH** (hoặc thêm `C:\Program Files\mosquitto` vào PATH).

**Chạy broker** — mở terminal **mới**, giữ chạy:

```powershell
cd D:\vđkck\server
powershell -ExecutionPolicy Bypass -File scripts\start_mosquitto.ps1
```

Hoặc (CMD/PowerShell **Run as Administrator**):

```powershell
net start mosquitto
```

Kiểm tra: broker lắng nghe `localhost:1883`.

### 2. Server Django

```bash
cd server
python -m venv venv
venv\Scripts\activate          # Windows
pip install -r requirements.txt
python manage.py migrate
```

**Terminal 1** – web:

```bash
python manage.py runserver 0.0.0.0:8000
```

**Terminal 2** – MQTT bridge (bắt buộc để lưu DB + gửi lệnh):

```bash
python manage.py run_mqtt_bridge
```

Mở trình duyệt: **http://127.0.0.1:8000/**

### 3. Firmware ESP8266

1. Arduino IDE → Board **NodeMCU 1.0 (ESP-12E)**.
2. Cài thư viện: **PubSubClient** (Nick O'Leary).
3. Mở `firmware/solar_tracker_esp8266/solar_tracker_esp8266.ino`.
4. Sửa `WIFI_SSID`, `WIFI_PASSWORD`, `MQTT_SERVER` (IP máy chạy Django/Mosquitto).
5. Nạp code.

## Giao diện web (3 ô)

1. **Điều khiển**: trạng thái kết nối, Tự động / Thủ công, thanh kéo góc 2 servo.
2. **Nhật ký**: log ánh sáng + góc real-time; offline vẫn xem dữ liệu SQLite.
3. **Biểu đồ**: cường độ ánh sáng và góc servo theo thời gian.

## MQTT Topics

| Topic | Hướng |
|-------|--------|
| `solar/telemetry` | ESP → Server |
| `solar/status` | ESP → Server |
| `solar/command` | Server → ESP |
| `solar/alert` | Server → (cảnh báo) |

## Biến môi trường (tùy chọn)

```bash
set MQTT_BROKER_HOST=192.168.1.100
set MQTT_BROKER_PORT=1883
```

## Cấu trúc thư mục

```
├── firmware/solar_tracker_esp8266/   # Code Arduino ESP8266
├── server/                           # Django + SQLite + dashboard
└── README.md
```
