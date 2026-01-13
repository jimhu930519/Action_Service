#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// ========= 📶 使用者設定區 (請修改這裡) =========
const char* ssid = "你好我吃一點";      // ⚠️ 請改成你的 WiFi 名稱
const char* password = "11223344";    // ⚠️ 請改成你的 WiFi 密碼
const char* mqtt_server = "broker.emqx.io"; // 免費公共 MQTT 伺服器

// 設定你的專屬主題 (Topic)
const char* mqtt_topic = "CO/parking/nodeA"; 

// ========= ⚙️ 硬體與感測器設定 =========
#define DHTPIN 15     
#define DHTTYPE DHT22 
const int mq7Pin = 34;
const int pinBuzzer = 4; // 🔊 新增：蜂鳴器腳位

// MQ-7 參數
const float r_divider_1 = 10000.0; 
const float r_divider_2 = 15000.0; 
const float vcc = 5.0;     
const float coefficient_A = 99.0;  
const float coefficient_B = -1.5;  
const float RL = 1000.0;           
float R0 = 254.0; // ✅ 校正值 (Rs_clean_air / 27)

// 🚨 CO 警報門檻 (PPM)
// 勞工局規定工作場所容許濃度約為 35 ppm
// 如果你想測試容易一點，可以先改成 10.0
const float CO_ALARM_THRESHOLD = 10.0; 

// ========= 物件宣告 =========
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  dht.begin();
  pinMode(mq7Pin, INPUT);
  pinMode(pinBuzzer, OUTPUT); // 設定蜂鳴器為輸出

  // 🔊 開機測試：嗶兩聲
  Serial.println("🔊 System Start (Node A)...");
  beep(100); delay(100); beep(100);

  // 1. 連接 WiFi
  setup_wifi();

  // 2. 設定 MQTT 伺服器
  client.setServer(mqtt_server, 1883);
}

// 🔊 蜂鳴器叫聲函式
void beep(int duration) {
  digitalWrite(pinBuzzer, HIGH);
  delay(duration);
  digitalWrite(pinBuzzer, LOW);
}

void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("正在連接 WiFi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  // 等待連線
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("✅ WiFi 連線成功!");
  Serial.print("IP 位址: ");
  Serial.println(WiFi.localIP());
}

void reconnect() {
  // 斷線重連機制
  while (!client.connected()) {
    Serial.print("正在嘗試連接 MQTT Broker...");
    // 產生一個隨機的 Client ID 避免踢除
    String clientId = "ESP32_NodeA_";
    clientId += String(random(0xffff), HEX);
    
    if (client.connect(clientId.c_str())) {
      Serial.println("✅ 連線成功!");
    } else {
      Serial.print("失敗, rc=");
      Serial.print(client.state());
      Serial.println(" (5秒後重試)");
      delay(5000);
    }
  }
}

void loop() {
  // 檢查 MQTT 連線，斷了就重連
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  // --- 1. 讀取數據 ---
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  int adcRaw = analogRead(mq7Pin);
  float v_pin = adcRaw * (3.3 / 4095.0); 
  float v_sensor = v_pin * (r_divider_1 + r_divider_2) / r_divider_2; 
  if(v_sensor == 0) v_sensor = 0.01; 
  float Rs = (vcc - v_sensor) / v_sensor * RL;
  float ppm = coefficient_A * pow((Rs / R0), coefficient_B);

  // --- 2. 檢查數據是否有效 ---
  if (isnan(h) || isnan(t)) {
    Serial.println("感測器讀取失敗!");
    return;
  }

  // --- 3. 🚨 警報邏輯 ---
  if (ppm > CO_ALARM_THRESHOLD) {
    Serial.print("🚨 危險！一氧化碳濃度過高: ");
    Serial.print(ppm);
    Serial.println(" PPM");
    beep(100); delay(50); beep(100); delay(50); beep(100); delay(50); beep(100);
  }

  // --- 4. 打包數據 (JSON 格式) ---
  // {"temp": 25.5, "hum": 60.2, "co": 1.5}
  String msg = "{";
  msg += "\"temp\":"; msg += String(t, 1); msg += ",";
  msg += "\"hum\":";  msg += String(h, 1); msg += ",";
  msg += "\"co\":";   msg += String(ppm, 2);
  msg += "}";

  // --- 5. 發送數據 (Publish) ---
  client.publish(mqtt_topic, msg.c_str());

  // --- 6. 顯示在 Serial Monitor ---
  Serial.print("📡 Node A 數據: ");
  Serial.println(msg);

  // --- 7. 🔧 校正觀察數據 ---
  Serial.print("   [校正] ADC: ");
  Serial.print(adcRaw);
  Serial.print(" | V_pin: ");
  Serial.print(v_pin, 3);
  Serial.print("V | V_sensor: ");
  Serial.print(v_sensor, 3);
  Serial.print("V | Rs: ");
  Serial.print(Rs, 1);
  Serial.print(" ohm | Rs/R0: ");
  Serial.println(Rs / R0, 2);

  // 每 3 秒傳一次 (避免洗版太快)
  delay(1000);
}