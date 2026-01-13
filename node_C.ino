#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include "DHT.h"

// ========= 📶 1. WiFi / MQTT 設定 (請修改) =========
const char* ssid = "你好我吃一點";      // ⚠️ 請改成你的 WiFi 名稱
const char* password = "11223344";    // ⚠️ 請改成你的 WiFi 密碼
const char* mqtt_server = "broker.emqx.io"; 
const char* mqtt_topic = "CO/public_area/nodeC"; 

// ========= ⚙️ 2. 硬體腳位 =========
#define DHTPIN 15     
#define DHTTYPE DHT11
const int pinMQ135 = 34; // MQ-135
const int pinBuzzer = 4; // 蜂鳴器

// AGS10 I2C
#define AGS10_ADDR 0x1A 

// ========= 📏 3. 校正與警報參數 =========
const float voltage_divider_ratio = 2.0; 
float R0_MQ135 = 1450.0; // ✅ 你的校正值
const float para_A = 116.6; 
const float para_B = -2.769;

// 🚨 雙重警報閾值 🚨
const float MQ135_THRESHOLD = 10.0;  // MQ-135 超過 10 ppm 警報
const int TVOC_THRESHOLD = 1000;     // TVOC 超過 1000 ppb 警報 (可自行調整)

// ========= 物件宣告 =========
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  pinMode(pinMQ135, INPUT);
  pinMode(pinBuzzer, OUTPUT);

  // 開機測試：嗶兩聲
  Serial.println("🔊 系統啟動...");
  beep(100); delay(100); beep(100);

  dht.begin();
  Wire.begin(21, 22); 
  setup_wifi();
  client.setServer(mqtt_server, 1883);
}

// 蜂鳴器副程式
void beep(int duration) {
  digitalWrite(pinBuzzer, HIGH);
  delay(duration);
  digitalWrite(pinBuzzer, LOW);
}

void setup_wifi() {
  delay(10);
  Serial.print("連線 WiFi: "); Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
  }
  Serial.println("\n✅ WiFi OK!");
}

void reconnect() {
  while (!client.connected()) {
    String clientId = "ESP32_NodeC_" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("✅ MQTT OK!");
    } else {
      delay(5000);
    }
  }
}

int readAGS10() {
  Wire.beginTransmission(AGS10_ADDR);
  if (Wire.endTransmission() == 0) {
    Wire.requestFrom(AGS10_ADDR, 5);
    if (Wire.available() == 5) {
      Wire.read(); 
      int tvoc = 0;
      tvoc |= Wire.read(); tvoc <<= 8;
      tvoc |= Wire.read(); tvoc <<= 8;
      tvoc |= Wire.read(); 
      Wire.read(); 
      return tvoc; 
    }
  }
  return -1; 
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  // 1. 讀取
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int tvoc = readAGS10();

  // 2. 計算 MQ-135
  int raw = analogRead(pinMQ135);
  float voltage = (raw / 4095.0) * 3.3 * voltage_divider_ratio;
  if(voltage >= 5.0) voltage = 4.99; 
  if(voltage == 0) voltage = 0.01;
  float Rs = (5.0 - voltage) / voltage * 1000.0;
  float ppm = para_A * pow((Rs / R0_MQ135), para_B);

  // 3. 🚨 雙重警報邏輯 (Dual Alarm)
  bool alarmTriggered = false;

  // 檢查 MQ-135
  if (ppm > MQ135_THRESHOLD) {
    Serial.print("🚨 [警報] 空氣品質極差 (PPM: "); Serial.print(ppm); Serial.println(")");
    alarmTriggered = true;
  }

  // 檢查 TVOC (AGS10)
  if (tvoc > TVOC_THRESHOLD) {
    Serial.print("🚨 [警報] 有機氣體超標 (TVOC: "); Serial.print(tvoc); Serial.println(" ppb)");
    alarmTriggered = true;
  }

  // 如果任一條件觸發，就叫！
  if (alarmTriggered) {
    beep(100); delay(50); beep(100); delay(50); beep(100); delay(50); beep(100);

  }

  // 4. 上傳
  String msg = "{";
  msg += "\"temp\":" + String(t, 1) + ",";
  msg += "\"hum\":" + String(h, 1) + ",";
  if(tvoc >= 0) msg += "\"tvoc\":" + String(tvoc) + ",";
  else msg += "\"tvoc\":0,";
  msg += "\"air_quality\":" + String(ppm, 2);
  msg += "}";

  client.publish(mqtt_topic, msg.c_str());
  Serial.println("📡 Node C 上傳: " + msg);
  
  delay(1000);
}