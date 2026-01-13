#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include "DHT.h"

// ========= 📶 1. WiFi / MQTT 設定 (請修改這裡) =========
const char* ssid = "你好我吃一點";      // ⚠️ 請修改
const char* password = "11223344";    // ⚠️ 請修改
const char* mqtt_server = "broker.emqx.io"; 
const char* mqtt_topic = "CO/restaurant/nodeB"; // 餐廳節點 Topic
    
// ========= ⚙️ 2. 硬體腳位設定 =========
#define DHTPIN 15     
#define DHTTYPE DHT11

// MQ-2 接在 D32 (煙霧)
const int pinMQ2 = 32; 
// MQ-5 接在 D34 (瓦斯)
const int pinMQ5 = 34; 
// 蜂鳴器接在 D4
const int pinBuzzer = 4; 

// AGS10 I2C 位址 (TVOC)
#define AGS10_ADDR 0x1A 

// ========= 📏 3. 校正與警報參數 (關鍵修改區) =========
const float voltage_divider_ratio = 2.0; // 分壓 1:1

// --- MQ-5 (針對 LPG 液化瓦斯) ---
// ★★★ 校正修正：填入剛剛算出的 763 Ohm ★★★
float R0_MQ5 = 763.0;  
// 使用標準 LPG 曲線參數 (MQUnifiedsensor 庫標準)
const float coeff_A_MQ5 = 574.25; 
const float coeff_B_MQ5 = -2.222;

// --- MQ-2 (針對 Smoke 煙霧) ---
// ★★★ 校正修正：填入剛剛算出的 693 Ohm ★★★
float R0_MQ2 = 693.0;   
// 使用標準 Smoke 曲線參數
const float coeff_A_MQ2 = 36.737; 
const float coeff_B_MQ2 = -1.365;

// 🚨 警報門檻值 🚨
const float LPG_ALARM_LIMIT = 200.0;   // 瓦斯超過 200ppm 報警
const float SMOKE_ALARM_LIMIT = 200.0; // 煙霧超過 200ppm 報警
const int TVOC_ALARM_LIMIT = 3000;     // TVOC 超過 3000ppb 報警

// ========= 物件宣告 =========
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  dht.begin();
  
  // 啟動 I2C (SDA=21, SCL=22)
  Wire.begin(21, 22); 
  
  pinMode(pinMQ5, INPUT);
  pinMode(pinMQ2, INPUT);
  pinMode(pinBuzzer, OUTPUT); 

  // 🔊 開機測試：嗶兩聲
  Serial.println("🔊 Node B System Start (Calibrated)...");
  beep(100); delay(100); beep(100);

  setup_wifi();
  client.setServer(mqtt_server, 1883);
}

// 🔊 蜂鳴器副程式
void beep(int duration) {
  digitalWrite(pinBuzzer, HIGH);
  delay(duration);
  digitalWrite(pinBuzzer, LOW);
}

void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("連線 WiFi: "); Serial.println(ssid);
  WiFi.begin(ssid, password);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500); Serial.print(".");
    retry++;
  }
  if(WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ WiFi OK!");
  } else {
    Serial.println("\n⚠️ WiFi Failed (Offline Mode)");
  }
}

void reconnect() {
  // 如果 WiFi 斷了，不卡死，直接跳過 MQTT 重連嘗試
  if(WiFi.status() != WL_CONNECTED) return;

  while (!client.connected()) {
    String clientId = "ESP32_NodeB_" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("✅ MQTT Connected!");
    } else {
      Serial.print("MQTT 連線失敗, rc=");
      Serial.print(client.state());
      Serial.println(" 2秒後重試...");
      delay(2000);
    }
  }
}

// 讀取 AGS10 的副程式
int readAGS10() {
  Wire.beginTransmission(AGS10_ADDR);
  if (Wire.endTransmission() == 0) {
    Wire.requestFrom(AGS10_ADDR, 5);
    if (Wire.available() == 5) {
      Wire.read(); // status
      int tvoc = 0;
      tvoc |= Wire.read(); tvoc <<= 8;
      tvoc |= Wire.read(); tvoc <<= 8;
      tvoc |= Wire.read(); 
      Wire.read(); // CRC
      return tvoc; 
    }
  }
  return 0; // 讀取失敗歸零
}

void loop() {
  // 檢查連線
  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) reconnect();
    client.loop();
  }

  // --- 1. 讀取溫濕度與 TVOC ---
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int tvoc = readAGS10();
  
  if (isnan(h) || isnan(t)) { h = 0; t = 0; }

  // --- 2. 計算 MQ-5 (瓦斯) ---
  int rawMQ5 = analogRead(pinMQ5);
  float vMQ5 = (rawMQ5 / 4095.0) * 3.3 * voltage_divider_ratio;
  
  // 🛡️ 防呆
  if(vMQ5 < 0.1) vMQ5 = 0.1;
  if(vMQ5 >= 5.0) vMQ5 = 4.9; 

  float Rs_MQ5 = (5.0 - vMQ5) / vMQ5 * 1000.0;
  float ppm_LPG = coeff_A_MQ5 * pow((Rs_MQ5 / R0_MQ5), coeff_B_MQ5);

  // --- 3. 計算 MQ-2 (煙霧) ---
  int rawMQ2 = analogRead(pinMQ2);
  float vMQ2 = (rawMQ2 / 4095.0) * 3.3 * voltage_divider_ratio;
  
  // 🛡️ 防呆
  if(vMQ2 < 0.1) vMQ2 = 0.1;
  if(vMQ2 >= 5.0) vMQ2 = 4.9;

  float Rs_MQ2 = (5.0 - vMQ2) / vMQ2 * 1000.0;
  float ppm_Smoke = coeff_A_MQ2 * pow((Rs_MQ2 / R0_MQ2), coeff_B_MQ2);

  // 數值修整：如果剛好是乾淨空氣，數值極小可能顯示負數或亂跳，強制歸零
  if (ppm_LPG < 0) ppm_LPG = 0;
  if (ppm_Smoke < 0) ppm_Smoke = 0;

  // --- Debug 顯示區 ---
  Serial.println("------------------------------------------------");
  Serial.printf("Temp: %.1f C | Hum: %.1f %% | TVOC: %d ppb\n", t, h, tvoc);
  
  Serial.printf("[MQ-5 LPG]   V:%.2fV | Rs:%.0f | R0:%.0f | Ratio:%.2f | PPM: %.2f\n", 
                vMQ5, Rs_MQ5, R0_MQ5, Rs_MQ5/R0_MQ5, ppm_LPG);
                
  Serial.printf("[MQ-2 Smoke] V:%.2fV | Rs:%.0f | R0:%.0f | Ratio:%.2f | PPM: %.2f\n", 
                vMQ2, Rs_MQ2, R0_MQ2, Rs_MQ2/R0_MQ2, ppm_Smoke);

  // --- 4. 🚨 警報邏輯 ---
  bool alarmTriggered = false;

  if (ppm_LPG > LPG_ALARM_LIMIT) {
    Serial.println("🚨 [危險] 瓦斯(LPG) 外洩！");
    alarmTriggered = true;
  }
  if (ppm_Smoke > SMOKE_ALARM_LIMIT) {
    Serial.println("🚨 [危險] 偵測到煙霧！");
    alarmTriggered = true;
  }
  if (tvoc > TVOC_ALARM_LIMIT) {
    Serial.println("🚨 [警告] 空氣品質極差！");
    alarmTriggered = true;
  }

  if (alarmTriggered) {
    beep(100); delay(50); beep(100); 
  }

  // --- 5. 顯示與發送 (JSON) ---
  String msg = "{";
  msg += "\"temp\":" + String(t, 1) + ",";
  msg += "\"hum\":" + String(h, 1) + ",";
  msg += "\"lpg\":" + String(ppm_LPG, 1) + ",";
  msg += "\"smoke\":" + String(ppm_Smoke, 1) + ",";
  msg += "\"tvoc\":" + String(tvoc);
  msg += "}";

  if (client.connected()) {
    client.publish(mqtt_topic, msg.c_str());
    Serial.println("📡 MQTT 上傳成功: " + msg);
  } else {
    Serial.println("📡 (Offline) Data: " + msg);
  }
  
  delay(1000); 
}