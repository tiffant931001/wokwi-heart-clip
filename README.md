# 晃動感應愛心髮夾 — Wokwi 模擬版

XIAO ESP32-S3 + MPU6050 + ILI9341（代替 0.71 吋 GC9D01 圓螢幕）+ LED/220Ω（代替震動馬達）。

## 在 Wokwi 開啟

1. 到 <https://wokwi.com/github-import> 登入。
2. 貼上這個 repo 的網址，選 `tiffant931001/wokwi-heart-clip`。
3. 匯入後左邊會出現電路圖，按綠色 ▶ 執行。

## 檔案

| 檔案 | 內容 |
|---|---|
| `diagram.json` | 零件與接線 |
| `sketch.ino` | Arduino 程式 |
| `libraries.txt` | Adafruit GFX Library / Adafruit ILI9341 / Adafruit BusIO |

## 測試方式

1. 執行後螢幕中央出現紅色小愛心，LED 不亮。
2. 點 MPU6050，把 accelX 從 0 改成 3（或 −3）→ 愛心放大跳動 1.5 秒、LED 亮 0.3 秒。
3. 改回 0、再改一次 → 可以再次觸發。
4. Serial Monitor 會印出 `加速度變化量: x.xxx g` 與 `>>> 偵測到晃動！`。

## 可調參數（sketch.ino 最上方）

| 常數 | 作用 | 預設 |
|---|---|---|
| `SHAKE_THRESHOLD_G` | 晃動門檻（g） | 0.35 |
| `SHAKE_COOLDOWN_MS` | 兩次觸發最短間隔 | 700 |
| `ANIM_DURATION_MS` | 愛心跳動時間 | 1500 |
| `MOTOR_ON_MS` | LED（馬達）亮燈時間 | 300 |

## 接線

| 零件腳位 | XIAO |
|---|---|
| 螢幕 RST | D0 (GPIO1) |
| 螢幕 CS | D1 (GPIO2) |
| 螢幕 D/C | D3 (GPIO4) |
| 螢幕 SCK | D8 (GPIO7) |
| 螢幕 MOSI | D10 (GPIO9) |
| 螢幕 VCC、LED | 3V3 |
| 螢幕 GND | GND |
| MPU6050 SDA | D4 (GPIO5) |
| MPU6050 SCL | D5 (GPIO6) |
| MPU6050 VCC / GND | 3V3 / GND |
| LED 電路（D7 → 220Ω → LED → GND） | D7 (GPIO44) |

## 驗證狀態

- 已檢查：`diagram.json` 為合法 JSON、零件 ID 不重複、15 條連線腳位都存在；`sketch.ino` 用 arduino-cli + esp32 core 3.2.0 對 `esp32:esp32:XIAO_ESP32S3` 編譯通過。
- 未測試：沒有 wokwi-cli，未在 Wokwi 上實際執行過模擬；ILI9341 顯示偏移（`VIEW_X` / `VIEW_Y`）與晃動手感需在模擬中確認。
