# 智慧場域監控系統 (Smart Field Monitoring System)

即時環境監測儀表板，透過 ESP32 感測器節點收集數據，使用 MQTT 協議傳輸，並於 Web 介面即時顯示。

## 功能特色

- **即時監控** - 透過 MQTT over WebSocket 即時接收感測器數據
- **多節點支援** - 同時監控多個場域（停車場、美食街、公共區域）
- **警報系統** - 數值超標時自動觸發視覺警報
- **響應式設計** - 支援桌面與行動裝置
- **深色模式** - 自動偵測系統主題切換

## 監測項目

| 節點 | 位置 | 感測項目 |
|------|------|----------|
| Node A | 停車場 | 溫度、濕度、一氧化碳 (CO) |
| Node B | 美食街 | 瓦斯 (LPG)、煙霧、TVOC、溫度 |
| Node C | 公共區域 | 空氣品質、TVOC、溫度、濕度 |

## 技術架構

```
ESP32 感測器 → MQTT Broker → WebSocket → Web Dashboard
```

- **前端**: HTML5, CSS3, JavaScript
- **UI 框架**: Bootstrap 5
- **圖示**: Font Awesome 6
- **MQTT Client**: Paho MQTT JavaScript
- **MQTT Broker**: EMQX (broker.emqx.io:8084)

## 快速開始

1. 直接用瀏覽器開啟 `index.html`
2. 系統會自動連線至 MQTT Broker
3. 當 ESP32 節點開始發送數據，儀表板即會顯示即時資訊

## MQTT 主題格式

```
CO/parking/nodeA      # 停車場節點
CO/restaurant/nodeB   # 美食街節點
CO/public_area/nodeC  # 公共區域節點
```

### 數據格式 (JSON)

**Node A:**
```json
{
  "temp": 25.5,
  "hum": 60,
  "co": 10
}
```

**Node B:**
```json
{
  "lpg": 100,
  "smoke": 50,
  "tvoc": 200,
  "temp": 28
}
```

**Node C:**
```json
{
  "air_quality": 5,
  "tvoc": 150,
  "temp": 26,
  "hum": 55
}
```

## 警報閾值

| 項目 | 警告值 | 危險值 |
|------|--------|--------|
| CO | 25 PPM | 35 PPM |
| LPG | 300 PPM | 500 PPM |
| Smoke | 300 PPM | 500 PPM |
| TVOC | 300 ppb | 500 ppb |
| Air Quality | 7 PPM | 10 PPM |

## 授權條款

MIT License
