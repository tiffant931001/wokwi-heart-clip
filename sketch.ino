/*
  晃動感應愛心髮夾 —— Wokwi 模擬版
  ------------------------------------------------------------
  待機：中央顯示小愛心
  晃動：愛心放大跳動約 1.5 秒，LED（代替震動馬達）亮約 0.3 秒
  判定：用加速度「變化量」（這次讀值與上次讀值的差），
        靜止（含重力 1g）不會觸發。
  可調參數都在下面的常數區。
*/

#include <Wire.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// ══════════ 可調參數（要改就改這裡）══════════
static const float    SHAKE_THRESHOLD_G = 0.35f;   // 晃動門檻：加速度變化量（g）。越小越敏感
static const uint32_t SHAKE_COOLDOWN_MS = 700;     // 冷卻時間：兩次觸發最短間隔（毫秒）
static const uint32_t ANIM_DURATION_MS  = 1500;    // 愛心跳動持續時間（毫秒）
static const uint32_t MOTOR_ON_MS       = 300;     // LED（震動馬達）亮燈時間（毫秒）
static const uint32_t SAMPLE_INTERVAL_MS = 20;     // 多久讀一次感測器（毫秒）
static const uint32_t SERIAL_LOG_MS     = 250;     // Serial 印變化量的間隔（毫秒）

// ══════════ 腳位（對照接線表）══════════
// XIAO ESP32-S3 的 D0..D10 由核心定義：D0=GPIO1, D1=GPIO2, D3=GPIO4,
// D4=GPIO5, D5=GPIO6, D8=GPIO7, D10=GPIO9, D7=GPIO44
static const int8_t PIN_TFT_RST  = D0;    // 螢幕 RST  → GPIO1
static const int8_t PIN_TFT_CS   = D1;    // 螢幕 CS   → GPIO2
static const int8_t PIN_TFT_DC   = D3;    // 螢幕 D/C  → GPIO4
static const int8_t PIN_TFT_SCK  = D8;    // 螢幕 SCK  → GPIO7
static const int8_t PIN_TFT_MOSI = D10;   // 螢幕 MOSI → GPIO9
static const int8_t PIN_MPU_SDA  = D4;    // MPU6050 SDA → GPIO5
static const int8_t PIN_MPU_SCL  = D5;    // MPU6050 SCL → GPIO6
static const int8_t PIN_MOTOR    = D7;    // 模擬馬達的 LED → GPIO44

// ══════════ 畫面設定 ══════════
// 實體是 0.71 吋 160×160 圓螢幕，模擬用 ILI9341（240×320）。
// 只在中央 160×160 的方形範圍內作畫，其它保持黑色，看起來就像圓形區。
static const int16_t PANEL_W = 240;
static const int16_t PANEL_H = 320;
static const int16_t VIEW_SIZE = 160;                       // 圓螢幕的直徑
static const int16_t VIEW_X = (PANEL_W - VIEW_SIZE) / 2;     // 40
static const int16_t VIEW_Y = (PANEL_H - VIEW_SIZE) / 2;     // 80
static const int16_t VIEW_CX = VIEW_X + VIEW_SIZE / 2;       // 120
static const int16_t VIEW_CY = VIEW_Y + VIEW_SIZE / 2;       // 160

static const uint16_t COLOR_BG    = ILI9341_BLACK;
static const uint16_t COLOR_HEART = ILI9341_RED;

// 愛心的大小（每個「像素」畫成 scale×scale 的方塊）
static const uint8_t IDLE_SCALE = 4;    // 待機愛心：7×4 = 28 px 寬
static const uint8_t PEAK_SCALE = 11;   // 最大：77 px 寬（仍遠小於 160）

// ══════════ 硬體物件 ══════════
SPIClass spi(FSPI);
Adafruit_ILI9341 tft(&spi, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

// ══════════ 愛心圖案 ══════════
// 7 寬 × 6 高的像素愛心，'X' 代表要填色的格子
static const char *HEART_SHAPE[] = {
    " XX XX ",
    "XXXXXXX",
    "XXXXXXX",
    " XXXXX ",
    "  XXX  ",
    "   X   ",
};
static const uint8_t HEART_ROWS = 6;
static const uint8_t HEART_COLS = 7;

// ══════════ 狀態 ══════════
static float   accPrev[3]      = {0, 0, 1};   // 上一次讀到的加速度（g）
static bool    accPrevValid    = false;
static uint32_t tLastSample    = 0;
static uint32_t tLastLog       = 0;
static uint32_t tLastTrigger   = 0;
static bool    animating       = false;
static uint32_t tAnimStart     = 0;
static int8_t  drawnScale      = -1;          // 目前畫在螢幕上的愛心大小
static bool    motorOn         = false;
static uint32_t tMotorOn       = 0;

// ══════════ 畫愛心（獨立函式，之後要換圖案改這裡）══════════
// 回傳畫出來的寬高，方便只清這一塊
void heartDraw(int16_t cx, int16_t cy, uint8_t scale, uint16_t color,
               int16_t *outW, int16_t *outH) {
  int16_t w = HEART_COLS * scale;
  int16_t h = HEART_ROWS * scale;
  int16_t x0 = cx - w / 2;
  int16_t y0 = cy - h / 2;

  for (uint8_t r = 0; r < HEART_ROWS; r++) {
    for (uint8_t c = 0; c < HEART_COLS; c++) {
      if (HEART_SHAPE[r][c] == 'X') {
        tft.fillRect(x0 + c * scale, y0 + r * scale, scale, scale, color);
      }
    }
  }
  if (outW) *outW = w;
  if (outH) *outH = h;
}

// 只清掉上一次畫愛心那一塊，再畫新的 → 減少閃爍
void heartRedraw(uint8_t scale) {
  if (scale == drawnScale) return;

  if (drawnScale > 0) {
    int16_t w = HEART_COLS * drawnScale;
    int16_t h = HEART_ROWS * drawnScale;
    tft.fillRect(VIEW_CX - w / 2, VIEW_CY - h / 2, w, h, COLOR_BG);
  }

  int16_t w = 0, h = 0;
  heartDraw(VIEW_CX, VIEW_CY, scale, COLOR_HEART, &w, &h);
  drawnScale = scale;
}

// ══════════ MPU6050（直接讀 I2C，不需額外函式庫）══════════
static const uint8_t MPU_ADDR = 0x68;
static const uint8_t REG_PWR_MGMT_1 = 0x6B;
static const uint8_t REG_ACCEL_CONFIG = 0x1C;
static const uint8_t REG_ACCEL_XOUT_H = 0x3B;
static const float   LSB_PER_G = 16384.0f;      // ±2g 範圍

void mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

bool mpuInit() {
  Wire.begin(PIN_MPU_SDA, PIN_MPU_SCL, 100000UL);

  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x75);                              // WHO_AM_I
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 1) != 1) return false;
  uint8_t who = Wire.read();
  if (who != 0x68 && who != 0x72 && who != 0x70) return false;

  mpuWrite(REG_PWR_MGMT_1, 0x00);                // 解除睡眠
  delay(50);
  mpuWrite(REG_ACCEL_CONFIG, 0x00);              // ±2g
  return true;
}

bool mpuReadAccel(float *ax, float *ay, float *az) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(REG_ACCEL_XOUT_H);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 6) != 6) return false;

  int16_t rawX = (Wire.read() << 8) | Wire.read();
  int16_t rawY = (Wire.read() << 8) | Wire.read();
  int16_t rawZ = (Wire.read() << 8) | Wire.read();

  *ax = rawX / LSB_PER_G;
  *ay = rawY / LSB_PER_G;
  *az = rawZ / LSB_PER_G;
  return true;
}

// ══════════ 馬達（模擬用 LED 代替）══════════
void motorSet(bool on) {
  if (on == motorOn) return;
  motorOn = on;
  digitalWrite(PIN_MOTOR, on ? HIGH : LOW);
  if (on) tMotorOn = millis();
}

// ══════════ 跳動曲線 ══════════
// 1.5 秒內跳三下、幅度越來越小
uint8_t animScale(uint32_t now) {
  float p = (float)(now - tAnimStart) / (float)ANIM_DURATION_MS;   // 0..1
  if (p > 1.0f) p = 1.0f;
  float env  = 1.0f - p;                            // 逐漸變小
  float beat = fabsf(sinf(p * 3.0f * PI));          // 三下
  int16_t s = IDLE_SCALE + (int16_t)((PEAK_SCALE - IDLE_SCALE) * beat * env);
  if (s < IDLE_SCALE) s = IDLE_SCALE;
  if (s > PEAK_SCALE) s = PEAK_SCALE;
  return (uint8_t)s;
}

// ══════════ 初始化 ══════════
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== 晃動感應愛心髮夾（Wokwi 模擬版）===");

  pinMode(PIN_MOTOR, OUTPUT);
  digitalWrite(PIN_MOTOR, LOW);

  spi.begin(PIN_TFT_SCK, -1 /* 沒有 MISO */, PIN_TFT_MOSI, PIN_TFT_CS);
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(COLOR_BG);          // 全黑；圓形區以外本來就是黑的

  if (!mpuInit()) {
    Serial.println("[錯誤] 找不到 MPU6050，請檢查 SDA/SCL/VCC/GND 接線");
  } else {
    Serial.println("[OK] MPU6050 已就緒");
  }

  // 待機：小愛心
  heartRedraw(IDLE_SCALE);
  Serial.println("[待機] 晃動 MPU6050 的加速度數值來測試");
}

// ══════════ 主迴圈 ══════════
void loop() {
  uint32_t now = millis();

  // ---- 1. 取樣與晃動判定 ----
  if (now - tLastSample >= SAMPLE_INTERVAL_MS) {
    tLastSample = now;

    float a[3];
    if (mpuReadAccel(&a[0], &a[1], &a[2])) {
      if (accPrevValid) {
        // 變化量 = 這次與上次加速度向量的差（重力是固定值，會被消掉）
        float dx = a[0] - accPrev[0];
        float dy = a[1] - accPrev[1];
        float dz = a[2] - accPrev[2];
        float delta = sqrtf(dx * dx + dy * dy + dz * dz);

        if (now - tLastLog >= SERIAL_LOG_MS) {
          tLastLog = now;
          Serial.print("加速度變化量: ");
          Serial.print(delta, 3);
          Serial.print(" g  (ax=");
          Serial.print(a[0], 2);
          Serial.print(" ay=");
          Serial.print(a[1], 2);
          Serial.print(" az=");
          Serial.print(a[2], 2);
          Serial.println(")");
        }

        bool cooldownPassed = (now - tLastTrigger) >= SHAKE_COOLDOWN_MS;
        if (delta >= SHAKE_THRESHOLD_G && !animating && cooldownPassed) {
          Serial.print(">>> 偵測到晃動！變化量 ");
          Serial.print(delta, 3);
          Serial.println(" g → 愛心放大 + LED 亮");
          tLastTrigger = now;
          tAnimStart = now;
          animating = true;
          motorSet(true);          // LED 亮
        }
      }
      accPrev[0] = a[0];
      accPrev[1] = a[1];
      accPrev[2] = a[2];
      accPrevValid = true;
    }
  }

  // ---- 2. LED（馬達）亮 0.3 秒後關 ----
  if (motorOn && (now - tMotorOn) >= MOTOR_ON_MS) {
    motorSet(false);
  }

  // ---- 3. 跳動動畫 ----
  if (animating) {
    if (now - tAnimStart >= ANIM_DURATION_MS) {
      animating = false;
      heartRedraw(IDLE_SCALE);       // 回到小愛心
    } else {
      heartRedraw(animScale(now));   // 只重畫有變化的那塊
    }
  }
}
