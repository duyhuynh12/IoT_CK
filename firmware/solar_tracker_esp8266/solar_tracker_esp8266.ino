/*
 * He thong theo doi nang luong mat troi - ESP8266 NodeMCU
 *
 * Chan:
 *   PCF8591: SDA=D2(GPIO4), SCL=D1(GPIO5)
 *   Servo ngang: D5 (GPIO14)
 *   Servo doc:   D6 (GPIO12) - neu khong boot: chuyen day tin sang D7, doi PIN_SERVO_EL=13
 *   Mua DO: D3 (GPIO0) - neu khong boot duoc, thao day DO tam thoi
 *
 * Thu vien: ESP8266 core, PubSubClient, Wire
 */

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>

// ======== CONFIGURATION ========
// CAU HINH WIFI VA MQTT - HAY SUA CAC GIA TRI DUOI DAY
// (Nhung bien nay KHONG NEN hardcode trong production - dung EEPROM hoac LittleFS)
const char* WIFI_SSID     = "6 anh em siu nhan";    // <- SUA TEN WIFI
const char* WIFI_PASSWORD = "mangnhaembihu";        // <- SUA MAT KHAU WIFI
const char* MQTT_SERVER   = "192.168.1.13";        // <- SUA IP/HOSTNAME MQTT BROKER
const uint16_t MQTT_PORT  = 1883;
const char* MQTT_USER     = "";                      // De trong neu khong co auth
const char* MQTT_PASS     = "";                      // De trong neu khong co auth
const char* DEVICE_ID     = "solar_tracker_01";

const char* TOPIC_TELEMETRY = "solar/telemetry";
const char* TOPIC_STATUS    = "solar/status";
const char* TOPIC_COMMAND   = "solar/command";

#define PIN_SERVO_AZ    14   // D5
#define PIN_SERVO_EL    12   // D6 (theo mach). Treo boot -> doi 13 va day sang D7
#define PIN_RAIN_DO     0    // D3
#define PIN_RAIN_AO     2    // D4

#define PCF8591_ADDR    0x48
#define LDR_TL  0
#define LDR_TR  1
#define LDR_BL  2
#define LDR_BR  3

const int NGUONG_TOI       = 50;
const int GOC_NGHIENG_MUA  = 30;
const int TOC_DO_QUAY      = 80;
const int GOC_MIN          = 0;
const int GOC_MAX          = 180;
const unsigned long WIFI_TIMEOUT_MS = 25000;

WiFiClient espClient;
PubSubClient mqtt(espClient);

int gocAzimuth   = 90;
int gocElevation = 90;
bool cheDoTuDong = true;
bool coMua = false;
bool wifiOK = false;
bool servoSanSang = false;

int gocAzManual = 90;
int gocElManual = 90;

unsigned long thoiGianBuocAz = 0;
unsigned long thoiGianBuocEl = 0;
unsigned long thoiGianGuiMQTT  = 0;
unsigned long thoiGianReconnect = 0;
unsigned long thoiGianHeartbeat = 0;
unsigned long thoiGianWifiRetry = 0;

const unsigned long INTERVAL_TELEMETRY = 2000;
const unsigned long INTERVAL_RECONNECT = 5000;
const unsigned long INTERVAL_HEARTBEAT = 3000;

void yeildWatchdog() {
  yield();
  ESP.wdtFeed();
}

int docLDR(byte kenh) {
  Wire.beginTransmission(PCF8591_ADDR);
  Wire.write(0x40 | (kenh & 0x03));
  if (Wire.endTransmission() != 0) return 0;
  Wire.requestFrom((int)PCF8591_ADDR, 2);
  if (Wire.available()) Wire.read();
  if (Wire.available()) return Wire.read();
  return 0;
}

void guiXungServo(int pin, int goc) {
  if (!servoSanSang) return;
  goc = constrain(goc, GOC_MIN, GOC_MAX);
  int pulse = map(goc, 0, 180, 500, 2400);
  digitalWrite(pin, HIGH);
  delayMicroseconds(pulse);
  digitalWrite(pin, LOW);
  delayMicroseconds(20000 - pulse);
  yeildWatchdog();
}

void khoiTaoServo(int pin, int goc) {
  pinMode(pin, OUTPUT);
  for (int i = 0; i < 5; i++) {
    guiXungServo(pin, goc);
    delay(15);
    yeildWatchdog();
  }
}

bool docCamBienMua() {
  return digitalRead(PIN_RAIN_DO) == LOW;
}

void tinhGocTuLDR(int& targetAz, int& targetEl, int tl, int tr, int bl, int br) {
  int trai = tl + bl;
  int phai = tr + br;
  int tren = tl + tr;
  int duoi = bl + br;
  int tong = trai + phai;

  if (tong < NGUONG_TOI) {
    targetAz = 0;
    targetEl = 0;
    return;
  }
  float tiLeNgang = (float)phai / tong;
  targetAz = (int)(tiLeNgang * 180);
  int tongDoc = tren + duoi;
  if (tongDoc < 1) tongDoc = 1;
  float tiLeDoc = (float)duoi / tongDoc;
  targetEl = (int)(tiLeDoc * 180);
}

void buocGoc(int& hienTai, int mucTieu, unsigned long& thoiGianBuoc) {
  if (millis() - thoiGianBuoc < (unsigned long)TOC_DO_QUAY) return;
  if (hienTai < mucTieu) hienTai++;
  else if (hienTai > mucTieu) hienTai--;
  thoiGianBuoc = millis();
}

void apDungLogicMua(int& targetAz, int& targetEl, int tongAnhSang) {
  if (!coMua) return;
  if (tongAnhSang < NGUONG_TOI) {
    targetAz = 0;
    targetEl = 0;
  } else {
    targetEl = GOC_NGHIENG_MUA;
  }
}

int parseJsonInt(const String& msg, const char* key) {
  String needle = String("\"") + key + "\":";
  int idx = msg.indexOf(needle);
  if (idx < 0) return -1;
  
  // Tim vi tri dung cua con so
  int start = idx + needle.length();
  int endIdx = msg.indexOf(',', start);
  if (endIdx < 0) endIdx = msg.indexOf('}', start);
  if (endIdx < 0) return -1;
  
  // Trich va validate
  String numStr = msg.substring(start, endIdx);
  numStr.trim();
  if (numStr.length() == 0) return -1;
  return numStr.toInt();
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();

  Serial.print(F("Lenh MQTT: "));
  Serial.println(msg);

  if (msg.startsWith("manual,")) {
    cheDoTuDong = false;
    int p1 = msg.indexOf(',');
    int p2 = msg.indexOf(',', p1 + 1);
    if (p1 > 0 && p2 > p1) {
      gocAzManual = constrain(msg.substring(p1 + 1, p2).toInt(), GOC_MIN, GOC_MAX);
      gocElManual = constrain(msg.substring(p2 + 1).toInt(), GOC_MIN, GOC_MAX);
    }
  } else if (msg.indexOf("\"manual\"") >= 0 || msg.indexOf("manual") >= 0) {
    cheDoTuDong = false;
    int az = parseJsonInt(msg, "az");
    int el = parseJsonInt(msg, "el");
    if (az >= 0) gocAzManual = constrain(az, GOC_MIN, GOC_MAX);
    if (el >= 0) gocElManual = constrain(el, GOC_MIN, GOC_MAX);
  } else if (msg.indexOf("\"auto\"") >= 0 || msg == "auto") {
    cheDoTuDong = true;
    Serial.println(F("Che do: TU DONG"));
    return;
  } else {
    return;
  }

  // ĐÃ SỬA LỖI Ở ĐÂY: Bỏ macro F() để tương thích với Serial.printf
  Serial.printf("Che do: THU CONG -> Az:%d El:%d\n", gocAzManual, gocElManual);
}

void inLoiMQTT(int state) {
  Serial.print(F("MQTT loi "));
  Serial.println(state);
}

void connectMQTT() {
  if (mqtt.connected() || !wifiOK) return;
  String clientId = String(DEVICE_ID) + "_" + String(random(0xffff), HEX);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(10);
  bool ok = (strlen(MQTT_USER) > 0)
    ? mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS)
    : mqtt.connect(clientId.c_str());
  if (ok) {
    mqtt.subscribe(TOPIC_COMMAND);
    Serial.println(F(">>> MQTT OK <<<"));
    String status = "{\"device\":\"" + String(DEVICE_ID) + "\",\"online\":true}";
    mqtt.publish(TOPIC_STATUS, status.c_str(), true);
  } else {
    inLoiMQTT(mqtt.state());
  }
}

void guiTelemetry(int tl, int tr, int bl, int br, int tong) {
  String payload = "{";
  payload += "\"device\":\"" + String(DEVICE_ID) + "\",";
  payload += "\"ldr_tl\":" + String(tl) + ",";
  payload += "\"ldr_tr\":" + String(tr) + ",";
  payload += "\"ldr_bl\":" + String(bl) + ",";
  payload += "\"ldr_br\":" + String(br) + ",";
  payload += "\"light_total\":" + String(tong) + ",";
  payload += "\"azimuth\":" + String(gocAzimuth) + ",";
  payload += "\"elevation\":" + String(gocElevation) + ",";
  payload += "\"rain\":" + String(coMua ? "true" : "false") + ",";
  payload += "\"mode\":\"" + String(cheDoTuDong ? "auto" : "manual") + "\",";
  payload += "\"wifi_rssi\":" + String(WiFi.RSSI());
  payload += "}";
  mqtt.publish(TOPIC_TELEMETRY, payload.c_str());
}

void inLoiWiFi(uint8_t st) {
  Serial.print(F("WiFi that bai, ma "));
  Serial.print(st);
  Serial.print(F(": "));
  switch (st) {
    case WL_NO_SSID_AVAIL: Serial.println(F("Khong tim thay WiFi - sai ten mang (SSID)")); break;
    case WL_CONNECT_FAILED: Serial.println(F("Ket noi that bai - sai mat khau hoac WiFi 5GHz")); break;
    case WL_CONNECTION_LOST: Serial.println(F("Mat ket noi")); break;
    case WL_DISCONNECTED: Serial.println(F("Chua ket noi")); break;
    default: Serial.println(F("Loi khac - ESP chi dung WiFi 2.4GHz")); break;
  }
}

bool ketNoiWiFi() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.disconnect(true);
  delay(200);

  Serial.print(F("Dang ket noi WiFi: "));
  Serial.println(WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  int soCham = 0;
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) {
    delay(400);
    if (soCham < 40) {
      Serial.print('.');
      soCham++;
    }
    yeildWatchdog();
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    wifiOK = true;
    Serial.print(F("WiFi OK! IP ESP: "));
    Serial.println(WiFi.localIP());
    return true;
  }

  inLoiWiFi(WiFi.status());
  Serial.println(F("Van chay servo + LDR. Sua SSID/mat khau roi nap lai."));
  wifiOK = false;
  return false;
}

void setup() {
  // Chan servo OUTPUT (khong phai INPUT - se gay su co)
  pinMode(PIN_SERVO_AZ, OUTPUT);
  pinMode(PIN_SERVO_EL, OUTPUT);
  pinMode(PIN_RAIN_DO, INPUT);
  pinMode(PIN_RAIN_AO, INPUT);

  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println(F("========================================"));
  Serial.println(F("  SOLAR TRACKER - FIRMWARE MOI v2"));
  Serial.println(F("  (Neu thay 'Hay truy cap IP' = code CU)"));
  Serial.println(F("========================================"));

  Wire.begin(4, 5);
  Wire.setClock(100000);

  // Ket noi WiFi TRUOC khi quay servo (giam reset nguon)
  ketNoiWiFi();

  ESP.wdtEnable(15000);
  servoSanSang = true;
  khoiTaoServo(PIN_SERVO_AZ, gocAzimuth);
  khoiTaoServo(PIN_SERVO_EL, gocElevation);
  Serial.println(F("Servo san sang"));

  if (wifiOK) {
    mqtt.setServer(MQTT_SERVER, MQTT_PORT);
    mqtt.setCallback(mqttCallback);
    mqtt.setBufferSize(512);
    connectMQTT();
  }

  Serial.print(F("MQTT server: "));
  Serial.println(MQTT_SERVER);
  Serial.println(F("He thong dang chay..."));
}

void loop() {
  yeildWatchdog();

  if (WiFi.status() != WL_CONNECTED) {
    wifiOK = false;
    if (millis() - thoiGianWifiRetry > 20000) {
      Serial.println(F("Thu ket noi WiFi lai..."));
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      thoiGianWifiRetry = millis();
    }
  } else {
    wifiOK = true;
    if (!mqtt.connected() && millis() - thoiGianReconnect >= INTERVAL_RECONNECT) {
      connectMQTT();
      thoiGianReconnect = millis();
    } else if (mqtt.connected()) {
      mqtt.loop();
    }
  }

  int tl = docLDR(LDR_TL);
  int tr = docLDR(LDR_TR);
  int bl = docLDR(LDR_BL);
  int br = docLDR(LDR_BR);
  int tongAnhSang = tl + tr + bl + br;
  coMua = docCamBienMua();

  int targetAz = gocAzimuth;
  int targetEl = gocElevation;

  if (cheDoTuDong) {
    tinhGocTuLDR(targetAz, targetEl, tl, tr, bl, br);
    apDungLogicMua(targetAz, targetEl, tongAnhSang);
    buocGoc(gocAzimuth, targetAz, thoiGianBuocAz);
    buocGoc(gocElevation, targetEl, thoiGianBuocEl);
  } else {
    buocGoc(gocAzimuth, constrain(gocAzManual, GOC_MIN, GOC_MAX), thoiGianBuocAz);
    buocGoc(gocElevation, constrain(gocElManual, GOC_MIN, GOC_MAX), thoiGianBuocEl);
  }

  gocAzimuth   = constrain(gocAzimuth, GOC_MIN, GOC_MAX);
  gocElevation = constrain(gocElevation, GOC_MIN, GOC_MAX);

  guiXungServo(PIN_SERVO_AZ, gocAzimuth);
  guiXungServo(PIN_SERVO_EL, gocElevation);

  if (millis() - thoiGianGuiMQTT >= INTERVAL_TELEMETRY) {
    if (mqtt.connected()) {
      guiTelemetry(tl, tr, bl, br, tongAnhSang);
    }
    thoiGianGuiMQTT = millis();
  }

  if (millis() - thoiGianHeartbeat >= INTERVAL_HEARTBEAT) {
    Serial.printf("Song | WiFi:%s MQTT:%s | TL:%d TR:%d BL:%d BR:%d Az:%d El:%d\n",
      wifiOK ? "OK" : "NO",
      mqtt.connected() ? "OK" : "NO",
      tl, tr, bl, br, gocAzimuth, gocElevation);
    thoiGianHeartbeat = millis();
  }
}