// ================= FREERTOS PART 1 START =================
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_NeoPixel.h>
#include <ESP32Servo.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <driver/i2s.h>
#include <mbedtls/base64.h>
#include <ArduinoOTA.h>
#include <BLEDevice.h>
#include <time.h>
#include <math.h>
#include <ESP8266SAM.h>
#include <AudioOutputI2S.h>
#include "SerialProtocol.h"

// Locked Additional Pins (Ultrasonic removed from S3 -> shifted to NodeMCU)
#define S3_GYRO_SDA 21
#define S3_GYRO_SCL 47
#define S3_DS18B20_PIN 13
#define S3_TOUCH_VISION 13
#define S3_BACK_TRIG 38
#define S3_BACK_ECHO 3

// Manual Settings (Saved in Flash via Chrome)
String wifiSsid = "realme narzo 60 X", wifiPass = "087654821", geminiKey = "";
int micSensitivity = 850, eyeTheme = 0, animStyle = 0, gfxBrightness = 220;
bool btEnabled = true; String btName = "Datuliya-AI-02";
int gateCloseAngle = 90, gateOpenAngle = 150; bool isGateOpen = false;
String gateOpenUrl = "", gateCloseUrl = "", sdAudioFiles = "";

Preferences prefs;
WebServer s3Server(80);
SPIClass spiTFT(FSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&spiTFT, S3_TFT_CS, S3_TFT_DC, S3_TFT_RST);
Adafruit_NeoPixel matrix(S3_MATRIX_COUNT, S3_MATRIX_PIN, NEO_GRB + NEO_KHZ800);
Servo neckServo;

// DS18B20 Temperature Sensor Setup on GPIO 13
OneWire oneWire(S3_DS18B20_PIN);
DallasTemperature ds18b20(&oneWire);

// Donald Duck Cartoon Voice Setup
AudioOutputI2S *samOut = NULL;
ESP8266SAM *sam = NULL;

// FreeRTOS Mutex & Shared Face State
SemaphoreHandle_t tftMutex;
volatile int uiEmotion = 1;
volatile bool uiMouthOpen = false;
String uiTag = "READY!";
uint16_t uiTagCol = ST77XX_CYAN;
String uiMsg = "Booting...";
volatile bool triggerVoiceReq = false;
volatile bool triggerAbcReq = false;
volatile bool trigger123Req = false;
volatile bool isBusyAudio = false;
unsigned long lastEyeAnim = 0;
int lastVuSent = -1;

#define SAMPLE_RATE 8000
#define NUM_SAMPLES 16000
int micBaseline = 400, headTouchTh = 60000, bodyTouchTh = 60000, visionTouchTh = 60000;
float roomTemp = 26.0, roomHum = 55.0;
unsigned long lastDhtRead = 0, followUpUntil = 0, lastAutoMove = 0, nextAutoInt = 6000;
int eyeLookOffset = 0; bool isBlinking = false; String lastMsgDrawn = "";

#define MAX_HISTORY 6
String chatHistory[MAX_HISTORY]; int chatCount = 0;
String learnedProfile = "Baby ki umar 1.4 saal hai. Naam Datuliya hai.";

const int stepSeq[8][4] = {{1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1}};

const uint8_t font5x7[36][5] = {
  {0x7F,0x11,0x11,0x11,0x7F},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},
  {0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},
  {0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
  {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},
  {0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
  {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
  {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
  {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},
  {0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E}
};

const char* abcWords[26] = {
  "A - Apple (Seb)","B - Ball (Gend)","C - Cat (Billi)","D - Dog (Kutta)","E - Elephant (Haathi)","F - Fish (Machhli)",
  "G - Grapes","H - Horse","I - IceCream","J - Jug","K - Kite","L - Lion (Sher)","M - Monkey (Bandar)",
  "N - Nest","O - Orange","P - Parrot","Q - Queen","R - Rabbit","S - Sun (Suraj)","T - Tiger (Baagh)",
  "U - Umbrella","V - Van","W - Watch","X - X-mas","Y - Yak","Z - Zebra"
};
const char* numWords[10] = {"1 - Ek","2 - Do","3 - Teen","4 - Chaar","5 - Paanch","6 - Chhah","7 - Saat","8 - Aath","9 - Nau","10 - Das"};

void setFaceState(int emo, const char* tag, uint16_t col, String msg, bool mouth) {
  if (xSemaphoreTake(tftMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    uiEmotion = emo; uiTag = tag; uiTagCol = col; uiMsg = msg; uiMouthOpen = mouth;
    xSemaphoreGive(tftMutex);
  }
}

void setupSensors() {
  ds18b20.begin();
  ds18b20.requestTemperatures();
  float t = ds18b20.getTempCByIndex(0);
  if (t > -50.0 && t < 120.0) roomTemp = t;

  Wire.begin(S3_GYRO_SDA, S3_GYRO_SCL);
  pinMode(S3_BACK_TRIG, OUTPUT);
pinMode(S3_BACK_ECHO, INPUT);
  
  Wire.beginTransmission(0x68); Wire.write(0x6B); Wire.write(0); Wire.endTransmission(true);
}

float readRoomTemperature() {
  ds18b20.requestTemperatures();
  float t = ds18b20.getTempCByIndex(0);
  if (t > -50.0 && t < 120.0) roomTemp = t;
  return roomTemp;
}

bool checkRobotTilted() {
  Wire.beginTransmission(0x68); Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  Wire.requestFrom(0x68, 6, true);
  if (Wire.available() < 6) return false;
  int16_t ax = Wire.read() << 8 | Wire.read();
  int16_t ay = Wire.read() << 8 | Wire.read();
  Wire.read(); Wire.read();
  return (abs(ax) > 7000 || abs(ay) > 7000);
}

void setupSteppers() {
  int p[8] = {S3_STEP1_P1,S3_STEP1_P2,S3_STEP1_P3,S3_STEP1_P4,S3_STEP2_P1,S3_STEP2_P2,S3_STEP2_P3,S3_STEP2_P4};
  for (int i = 0; i < 8; i++) { pinMode(p[i], OUTPUT); digitalWrite(p[i], LOW); }
}

void moveBothArms(int steps, int d1, int d2, int ms = 4) {
  int p1[4] = {S3_STEP1_P1,S3_STEP1_P2,S3_STEP1_P3,S3_STEP1_P4};
  int p2[4] = {S3_STEP2_P1,S3_STEP2_P2,S3_STEP2_P3,S3_STEP2_P4};
  static int i1 = 0, i2 = 0;
  for (int s = 0; s < steps; s++) {
    if (d1) { i1 = (i1 + d1 + 8) % 8; for (int i = 0; i < 4; i++) digitalWrite(p1[i], stepSeq[i1][i]); }
    if (d2) { i2 = (i2 + d2 + 8) % 8; for (int i = 0; i < 4; i++) digitalWrite(p2[i], stepSeq[i2][i]); }
    vTaskDelay(pdMS_TO_TICKS(ms));
  }
  for (int i = 0; i < 4; i++) { digitalWrite(p1[i], LOW); digitalWrite(p2[i], LOW); }
}

void setupI2SSpeaker(); // Forward declaration

void speakDonaldDuck(String hindiText) {
  Serial1.println(String(CMD_VU_LEVEL) + "4");
  i2s_driver_uninstall(I2S_NUM_0);

  if (!samOut) {
    samOut = new AudioOutputI2S(0, 0);
    samOut->SetPinout(S3_I2S_BCLK, S3_I2S_LRC, S3_I2S_DIN);
    samOut->SetGain(2.8);
  }
  if (!sam) {
    sam = new ESP8266SAM;
    sam->SetPitch(32);
    sam->SetSpeed(68);
    sam->SetThroat(110);
    sam->SetMouth(160);
  }
  sam->Say(samOut, hindiText.c_str());
  delay(80);
  Serial1.println(String(CMD_VU_LEVEL) + "0");
  setupI2SSpeaker();
}

void setupI2SSpeaker() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX), .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT, .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S, .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8, .dma_buf_len = 256, .use_apll = false, .tx_desc_auto_clear = true
  };
  i2s_pin_config_t pins = {.bck_io_num = S3_I2S_BCLK, .ws_io_num = S3_I2S_LRC, .data_out_num = S3_I2S_DIN, .data_in_num = I2S_PIN_NO_CHANGE};
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
}

void playTone(int freq, int ms) {
  Serial1.println(String(CMD_VU_LEVEL) + "4");
  int samples = (16000 * ms) / 1000; int16_t s[2]; size_t w;
  for (int i = 0; i < samples; i++) {
    s[0] = s[1] = (int16_t)(sin((2.0 * PI * freq * i) / 16000.0) * 6500.0);
    i2s_write(I2S_NUM_0, s, sizeof(s), &w, portMAX_DELAY);
  }
  Serial1.println(String(CMD_VU_LEVEL) + "0");
}

void applyBluetoothState() {
  if (btEnabled && !BLEDevice::getInitialized()) { BLEDevice::init(btName.c_str()); BLEDevice::getAdvertising()->start(); }
  else if (!btEnabled && BLEDevice::getInitialized()) BLEDevice::deinit(false);
}

void setGateState(bool openIt) {
  isGateOpen = openIt;
  neckServo.write(openIt ? gateOpenAngle : gateCloseAngle);
  Serial1.println(openIt ? "GATE:OPEN" : "GATE:CLOSE");
  String u = openIt ? gateOpenUrl : gateCloseUrl;
  if (u.length() > 8) { WiFiClient c; HTTPClient h; h.setTimeout(2500); if (h.begin(c, u)) { h.GET(); h.end(); } }
}

int xyToZigZag(int x, int y) {
  if (x < 0 || x > 7 || y < 0 || y > 7) return -1;
  return (y % 2 == 0) ? ((y * 8) + x) : ((y * 8) + (7 - x));
}

void setZigZagPixel(int x, int y, uint32_t col) {
  int idx = xyToZigZag(x, y);
  if (idx >= 0 && idx < S3_MATRIX_COUNT) matrix.setPixelColor(idx, col);
}

void drawMatrixGlyph(int idx, uint32_t col) {
  matrix.clear();
  if (idx >= 0 && idx < 36) {
    for (int c = 0; c < 5; c++) {
      for (int r = 0; r < 7; r++) {
        if (font5x7[idx][c] & (1 << r)) setZigZagPixel(c + 1, r, col);
      }
    }
  }
  matrix.show();
}

void setMatrixHeart() {
  matrix.clear();
  const uint8_t heartMap[8] = {
    0b00000000, 0b01100110, 0b11111111, 0b11111111,
    0b01111110, 0b00111100, 0b00011000, 0b00000000
  };
  uint32_t pink = matrix.Color(255, 0, 80);
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++)
      if (heartMap[y] & (1 << (7 - x))) setZigZagPixel(x, y, pink);
  matrix.show();
}

void setMatrixSmile(uint32_t col) {
  matrix.clear();
  const uint8_t smileMap[8] = {
    0b00000000, 0b00100100, 0b00100100, 0b00000000,
    0b01000010, 0b00111100, 0b00000000, 0b00000000
  };
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++)
      if (smileMap[y] & (1 << (7 - x))) setZigZagPixel(x, y, col);
  matrix.show();
}

void setMatrixEqualizer(int vu) {
  matrix.clear();
  for (int x = 0; x < 8; x++) {
    int h = constrain(vu + random(1, 5), 1, 8);
    uint32_t c = (x % 2 == 0) ? matrix.Color(0, 220, 255) : matrix.Color(255, 20, 140);
    for (int row = 0; row < h; row++) setZigZagPixel(x, 7 - row, c);
  }
  matrix.show();
}


uint16_t getEyeColor() {
  return (eyeTheme == 1) ? 0xF81F : (eyeTheme == 2 ? 0x07E0 : (eyeTheme == 3 ? 0xFFE0 : 0x07FF));
}

void renderCurrentFace() {
  int emo; String tag, msg; uint16_t tagCol; bool mouthOpen;
  if (xSemaphoreTake(tftMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;
  emo = uiEmotion; tag = uiTag; tagCol = uiTagCol; msg = uiMsg; mouthOpen = uiMouthOpen;
  xSemaphoreGive(tftMutex);

  tft.fillRect(0, 0, 160, 52, ST77XX_BLACK);
  uint16_t eCol = getEyeColor();
  int lx = 24 + eyeLookOffset, rx = 92 + eyeLookOffset, ew = 44, eh = 30;

  if (isBlinking || emo == 4) {
    tft.fillRoundRect(lx, 20, ew, 5, 2, eCol); tft.fillRoundRect(rx, 20, ew, 5, 2, eCol);
  } else if (emo == 1) {
    tft.fillRoundRect(lx, 8, ew, 26, 12, eCol); tft.fillCircle(lx + 22, 32, 16, ST77XX_BLACK);
    tft.fillRoundRect(rx, 8, ew, 26, 12, eCol); tft.fillCircle(rx + 22, 32, 16, ST77XX_BLACK);
    tft.fillCircle(lx + 4, 34, 4, 0xF810); tft.fillCircle(rx + 40, 34, 4, 0xF810);
  } else if (emo == 2) {
    tft.fillRoundRect(lx, 10, ew, 22, 8, eCol); tft.fillTriangle(lx - 2, 8, lx + 46, 8, lx + 46, 20, ST77XX_BLACK);
    tft.fillRoundRect(rx, 10, ew, 22, 8, eCol); tft.fillTriangle(rx - 2, 8, rx + 46, 8, rx - 2, 20, ST77XX_BLACK);
  } else {
    int h = (emo == 3) ? 34 : eh;
    tft.fillRoundRect(lx, 6, ew, h, 10, eCol); tft.fillRoundRect(rx, 6, ew, h, 10, eCol);
    tft.fillCircle(lx + 13, 14, 5, ST77XX_WHITE); tft.fillCircle(rx + 13, 14, 5, ST77XX_WHITE);
  }

  if (emo == 2) tft.drawFastHLine(70, 42, 20, ST77XX_ORANGE);
  else if (mouthOpen) { tft.fillRoundRect(68, 37, 24, 12, 6, ST77XX_RED); tft.fillRoundRect(73, 44, 14, 4, 2, 0xFBAE); }
  else { tft.drawCircle(80, 39, 7, eCol); tft.fillRect(71, 31, 19, 8, ST77XX_BLACK); }

  String hdr = tag + "|" + msg;
  if (hdr != lastMsgDrawn) {
    lastMsgDrawn = hdr;
    tft.fillRect(0, 52, 160, 68, ST77XX_BLACK);
    tft.setTextSize(1); tft.setTextColor(tagCol); tft.setCursor(6, 54); tft.print(tag);
    tft.drawFastHLine(6, 64, 148, 0x3186);
    tft.setTextColor(ST77XX_WHITE);
    int cx = 6, cy = 68; tft.setCursor(cx, cy);
    for (unsigned int i = 0; i < msg.length(); i++) {
      if (msg[i] == '\n' || cx + 6 > 154) { cx = 6; cy += 10; if (cy > 116) break; tft.setCursor(cx, cy); if (msg[i] == ' ' || msg[i] == '\n') continue; }
      tft.print(msg[i]); cx += 6;
    }
  }
}

void playKidsABC() {
  int n[] = {523,587,659,698,784,880,988,1046};
  for (int i = 0; i < 26; i++) {
    drawMatrixGlyph(i, matrix.gamma32(matrix.ColorHSV(i * 2500)));
    setFaceState(1, "KIDS ABC LEARN", ST77XX_YELLOW, abcWords[i], true);
    playTone(n[i % 8], 130); vTaskDelay(pdMS_TO_TICKS(30)); playTone(n[(i + 2) % 8], 150);
    setFaceState(1, "KIDS ABC LEARN", ST77XX_YELLOW, abcWords[i], false);
    if (i % 4 == 0) moveBothArms(80, 1, -1, 2);
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  setMatrixHeart();
}

void playKids123() {
  int n[] = {523,587,659,698,784,880,988,1046,1175,1318};
  for (int i = 0; i < 10; i++) {
    drawMatrixGlyph(i == 9 ? 27 : (27 + i), matrix.gamma32(matrix.ColorHSV(i * 6000)));
    setFaceState(1, "KIDS 123 COUNT", ST77XX_GREEN, numWords[i], true);
    playTone(n[i], 150); vTaskDelay(pdMS_TO_TICKS(40)); playTone(n[i] + 150, 150);
    setFaceState(1, "KIDS 123 COUNT", ST77XX_GREEN, numWords[i], false);
    moveBothArms(70, 1, 1, 2); vTaskDelay(pdMS_TO_TICKS(350));
  }
  setMatrixHeart();
}

void doAutonomousNakhre() {
  int m = random(1, 5);
  if (m == 1) { setFaceState(2, "EMO NAKHRE", ST77XX_ORANGE, "Hmph! Mujhse baat nahi ki!", false); neckServo.write(60); playTone(380, 150); vTaskDelay(pdMS_TO_TICKS(900)); neckServo.write(gateCloseAngle); }
  else if (m == 2) { setFaceState(1, "HAPPY MOOD", ST77XX_MAGENTA, "Yay! Datuliya khush hai!", true); setMatrixHeart(); moveBothArms(180, 1, -1, 2); moveBothArms(180, -1, 1, 2); }
  else { eyeLookOffset = -10; setFaceState(0, "CURIOUS...", ST77XX_CYAN, "Kya ho raha hai?", false); vTaskDelay(pdMS_TO_TICKS(400)); eyeLookOffset = 10; setFaceState(0, "CURIOUS...", ST77XX_CYAN, "Kaun hai wahan?", false); vTaskDelay(pdMS_TO_TICKS(400)); eyeLookOffset = 0; }
  lastAutoMove = millis(); nextAutoInt = random(9000, 16000);
}
// ==================== FREERTOS PART 1 END ====================

// ==================== FREERTOS PART 2 START ====================
bool mpuConnected = false;
String customApiUrl = "";

bool detectMPU6050() {
  Wire.beginTransmission(0x68);
  return (Wire.endTransmission() == 0);
}

void setupWebServer() {
  s3Server.on("/", HTTP_GET, []() {
    String ip = WiFi.localIP().toString();
    String h = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'><style>";
    h += "body{font-family:sans-serif;background:#0f1115;color:#fff;padding:12px;}.box{background:#1b1f27;padding:12px;border-radius:10px;margin-bottom:12px;}";
    h += "input,select{width:100%;padding:9px;margin:4px 0 10px;border-radius:6px;border:1px solid #333;background:#12141a;color:#fff;box-sizing:border-box;}";
    h += ".btn{display:inline-block;padding:9px 12px;border-radius:6px;text-decoration:none;font-weight:bold;color:#fff;margin:3px;}";
    h += "button{width:100%;background:#00c853;color:#fff;padding:12px;border:none;border-radius:8px;font-size:16px;font-weight:bold;}</style></head><body>";
    h += "<h2>Datuliya AI Control</h2><p>Temp: <b>" + String(roomTemp, 1) + " C</b> | Chassis: NodeMCU Active</p>";
    

    h += "<div class='box'><h3>1. Gate, Kids Learning & Vision</h3>";
    h += "<a class='btn' style='background:#00b0ff;' href='/gate/open'>OPEN GATE</a>";
    h += "<a class='btn' style='background:#ff5252;' href='/gate/close'>CLOSE GATE</a>";
    h += "<a class='btn' style='background:#ffab00;color:#000;' href='/learn_abc'>PLAY ABC</a>";
    h += "<a class='btn' style='background:#00e676;color:#000;' href='/learn_123'>PLAY 123</a>";
    h += "<a class='btn' style='background:#aa00ff;' href='/vision_scan'>VISION AI</a>";
    h += "<a class='btn' style='background:#607d8b;' href='/reset_chat'>NEW TOPIC</a><br><small>Gate URLs: http://" + ip + "/gate/open | /gate/close</small></div>";

    h += "<div class='box'><h3>2. CAM SD Card Music Player <a class='btn' style='background:#2979ff;padding:4px 8px;' href='/sync_sd'>Refresh</a></h3>";
    if (sdAudioFiles.length() > 0) {
      int start = 0;
      while (true) {
        int comma = sdAudioFiles.indexOf(',', start);
        String fn = (comma < 0) ? sdAudioFiles.substring(start) : sdAudioFiles.substring(start, comma);
        if (fn.length() > 2) h += "<a class='btn' style='background:#00897b;' href='/play_sd?f=" + fn + "'>PLAY: " + fn + "</a>";
        if (comma < 0) break; start = comma + 1;
      }
    } else h += "<small>No files synced yet. Click Refresh.</small>";
    h += "</div>";

    h += "<form method='POST' action='/save'><div class='box'><h3>3. Manual API Key, Custom URL & Wi-Fi</h3>";
    h += "<input type='text' name='apikey' value='" + geminiKey + "' placeholder='Gemini API Key (AQ... / AIza...)'>";
    h += "<input type='text' name='apiurl' value='" + customApiUrl + "' placeholder='Custom API URL (Optional - Auto AQ/AIza)'>";
    h += "<input type='text' name='ssid' value='" + wifiSsid + "'><input type='text' name='pass' value='" + wifiPass + "'></div>";

    h += "<div class='box'><h3>4. Gate Angles, Custom URLs & BT</h3>";
    h += "<input type='number' name='gopen' value='" + String(gateOpenAngle) + "'><input type='number' name='gclose' value='" + String(gateCloseAngle) + "'>";
    h += "<input type='text' name='gopenurl' value='" + gateOpenUrl + "' placeholder='External Gate Open URL'>";
    h += "<input type='text' name='gcloseurl' value='" + gateCloseUrl + "' placeholder='External Gate Close URL'>";
    h += "<select name='bt'><option value='0'" + String(!btEnabled?" selected":"") + ">BT OFF</option><option value='1'" + String(btEnabled?" selected":"") + ">BT ON</option></select>";
    h += "<input type='text' name='btname' value='" + btName + "'></div>";

    h += "<div class='box'><h3>5. Mic (" + String(micSensitivity) + ") & Graphics</h3>";
    h += "<input type='range' name='mic' min='200' max='2400' value='" + String(micSensitivity) + "'>";
    h += "<select name='color'><option value='0'" + String(eyeTheme==0?" selected":"") + ">Cyan</option><option value='1'" + String(eyeTheme==1?" selected":"") + ">Pink</option><option value='2'" + String(eyeTheme==2?" selected":"") + ">Green</option><option value='3'" + String(eyeTheme==3?" selected":"") + ">Gold</option></select>";
    h += "<select name='anim'><option value='0'" + String(animStyle==0?" selected":"") + ">Auto Nakhre</option><option value='1'" + String(animStyle==1?" selected":"") + ">Blink</option><option value='2'" + String(animStyle==2?" selected":"") + ">Happy</option><option value='3'" + String(animStyle==3?" selected":"") + ">Sleepy</option></select>";
    h += "<input type='range' name='bright' min='20' max='255' value='" + String(gfxBrightness) + "'></div>";
    h += "<button type='submit'>SAVE SETTINGS</button></form></body></html>";
    s3Server.send(200, "text/html", h);
  });

  s3Server.on("/gate/open", HTTP_GET, []() { setGateState(true); s3Server.send(200, "text/html", "Gate Opened! <a href='/'>Back</a>"); });
  s3Server.on("/gate/close", HTTP_GET, []() { setGateState(false); s3Server.send(200, "text/html", "Gate Closed! <a href='/'>Back</a>"); });
  s3Server.on("/gate/toggle", HTTP_GET, []() { setGateState(!isGateOpen); s3Server.send(200, "text/plain", isGateOpen ? "OPEN" : "CLOSED"); });
  s3Server.on("/learn_abc", HTTP_GET, []() { triggerAbcReq = true; s3Server.sendHeader("Location", "/"); s3Server.send(303); });
  s3Server.on("/learn_123", HTTP_GET, []() { trigger123Req = true; s3Server.sendHeader("Location", "/"); s3Server.send(303); });
  s3Server.on("/vision_scan", HTTP_GET, []() { Serial2.println("CAM:VISION_AI"); s3Server.sendHeader("Location", "/"); s3Server.send(303); });
  s3Server.on("/sync_sd", HTTP_GET, []() { Serial2.println("CAM:GET_LIST"); vTaskDelay(pdMS_TO_TICKS(150)); s3Server.sendHeader("Location", "/"); s3Server.send(303); });
  s3Server.on("/reset_chat", HTTP_GET, []() { chatCount = 0; followUpUntil = 0; s3Server.sendHeader("Location", "/"); s3Server.send(303); });
  s3Server.on("/play_sd", HTTP_GET, []() { if (s3Server.hasArg("f")) Serial2.println("CAM:PLAY:" + s3Server.arg("f")); s3Server.sendHeader("Location", "/"); s3Server.send(303); });

  s3Server.on("/save", HTTP_POST, []() {
    bool wChg = false;
    if (s3Server.hasArg("apikey")) { geminiKey = s3Server.arg("apikey"); geminiKey.trim(); prefs.putString("apikey", geminiKey); }
    if (s3Server.hasArg("apiurl")) { customApiUrl = s3Server.arg("apiurl"); customApiUrl.trim(); prefs.putString("apiurl", customApiUrl); }
    if (s3Server.hasArg("gopenurl")) { gateOpenUrl = s3Server.arg("gopenurl"); gateOpenUrl.trim(); prefs.putString("gopenurl", gateOpenUrl); }
    if (s3Server.hasArg("gcloseurl")) { gateCloseUrl = s3Server.arg("gcloseurl"); gateCloseUrl.trim(); prefs.putString("gcloseurl", gateCloseUrl); }
    if (s3Server.hasArg("ssid") && s3Server.hasArg("pass")) {
      String ns = s3Server.arg("ssid"); ns.trim(); String np = s3Server.arg("pass"); np.trim();
      if (ns.length() > 0 && (ns != wifiSsid || np != wifiPass)) { wifiSsid = ns; wifiPass = np; prefs.putString("ssid", wifiSsid); prefs.putString("pass", wifiPass); wChg = true; }
    }
    if (s3Server.hasArg("bt")) { btEnabled = (s3Server.arg("bt") == "1"); prefs.putBool("bt", btEnabled); }
    if (s3Server.hasArg("btname")) { btName = s3Server.arg("btname"); prefs.putString("btname", btName); }
    if (s3Server.hasArg("mic")) { micSensitivity = s3Server.arg("mic").toInt(); prefs.putInt("mic", micSensitivity); }
    if (s3Server.hasArg("gopen")) { gateOpenAngle = constrain(s3Server.arg("gopen").toInt(), 0, 180); prefs.putInt("gopen", gateOpenAngle); }
    if (s3Server.hasArg("gclose")) { gateCloseAngle = constrain(s3Server.arg("gclose").toInt(), 0, 180); prefs.putInt("gclose", gateCloseAngle); }
    if (s3Server.hasArg("color")) { eyeTheme = s3Server.arg("color").toInt(); prefs.putInt("color", eyeTheme); }
    if (s3Server.hasArg("anim")) { animStyle = s3Server.arg("anim").toInt(); prefs.putInt("anim", animStyle); }
    if (s3Server.hasArg("bright")) { gfxBrightness = s3Server.arg("bright").toInt(); prefs.putInt("bright", gfxBrightness); matrix.setBrightness(gfxBrightness); matrix.show(); }
    applyBluetoothState(); lastMsgDrawn = "";
    s3Server.send(200, "text/html", "<h2 style='color:green;'>Saved! <a href='/'>Back</a></h2>");
    playTone(1046, 150);
    if (wChg) { vTaskDelay(pdMS_TO_TICKS(700)); ESP.restart(); }
  });
  s3Server.begin();
}

String getLiveDateTimeIST() {
  struct tm ti;
  if (!getLocalTime(&ti, 1000)) return "Tuesday, 29 December 2026 (IST)";
  char buf[64]; strftime(buf, sizeof(buf), "%A, %d %B %Y, %I:%M %p IST", &ti);
  return String(buf);
}

String escapeJson(String s) {
  String out = "";
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"') out += "\\\""; else if (c == '\\') out += "\\\\"; else if (c == '\n') out += " "; else out += c;
  }
  return out;
}

void pushChatHistory(String entry) {
  if (chatCount < MAX_HISTORY) chatHistory[chatCount++] = entry;
  else { for (int i = 1; i < MAX_HISTORY; i++) chatHistory[i - 1] = chatHistory[i]; chatHistory[MAX_HISTORY - 1] = entry; }
}

String extractFinalReply(String json) {
  int lastK = -1, sf = 0;
  while (true) { int f = json.indexOf("\"text\"", sf); if (f < 0) break; lastK = f; sf = f + 6; }
  if (lastK < 0) return "";
  int s = json.indexOf("\"", json.indexOf(":", lastK) + 1);
  if (s < 0) return "";
  String out = "";
  for (unsigned int i = s + 1; i < json.length(); i++) {
    char c = json[i];
    if (c == '\\' && i + 1 < json.length()) {
      if (json[i + 1] == 'n') { out += ' '; i++; continue; }
      if (json[i + 1] == '"') { out += '"'; i++; continue; }
    }
    if (c == '"') break;
    out += c;
  }
  return out;
}

void sendToGemini(String promptText, const char* mimeType, const char* b64Data) {
  if (geminiKey.length() < 8) {
    setFaceState(2, "SET API KEY!", ST77XX_RED, "Chrome: http://" + WiFi.localIP().toString() + " me Key dalein!", false);
    playTone(300, 300); return;
  }

  WiFiClientSecure client;
  client.setInsecure();


  HTTPClient https;
  https.setTimeout(25000);
  https.setConnectTimeout(15000);

  bool isAq = geminiKey.startsWith("AQ.");
  String url = "";
  if (customApiUrl.length() > 10) {
    url = customApiUrl;
    if (url.indexOf("key=") < 0) url += (url.indexOf('?') >= 0 ? "&key=" : "?key=") + geminiKey;
  } else {
        url = "https://generativelanguage.";
    url += "googleapis.com";
    url += "/v1beta/models/gemini-2.5-flash:generateContent?key=" + geminiKey;
    
  }

  if (!https.begin(client, url)) {
    setFaceState(2, "NET ERR!", ST77XX_RED, "Server connect nahi hua!", false);
    playTone(200, 250); followUpUntil = 0; return;
  }

  https.addHeader("Content-Type", "application/json");
  if (isAq) https.addHeader("x-goog-api-key", geminiKey);

  String histCtx = "";
  for (int i = 0; i < chatCount; i++) histCtx += chatHistory[i] + " | ";

  String sys = "Tum Datuliya AI Robot ho. Aaj ki live tareekh: " + getLiveDateTimeIST() + ". ";
  sys += "Hamesha Google Search tool se aaj ka live rate, news ya fact batao. Profile: " + learnedProfile + " ";
  if (histCtx.length() > 0) sys += "Pichhli baatcheet: " + histCtx + " Is topic ko aage badhate hue jawab do. ";
  sys += "Hinglish me chhote jawab do (max 22 words).";

  String prefix = "{\"systemInstruction\":{\"parts\":[{\"text\":\"" + escapeJson(sys) + "\"}]},\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"" + escapeJson(promptText) + "\"}";
  bool hasAudio = (b64Data != NULL && strlen(b64Data) > 10);
  if (hasAudio) {
    prefix += ",{\"inlineData\":{\"mimeType\":\"" + String(mimeType) + "\",\"data\":\"";
  }
  String suffix = hasAudio ? "\"}]}],\"tools\":[{\"googleSearch\":{}}],\"generationConfig\":{\"maxOutputTokens\":260,\"temperature\":0.4}}"
                           : "}],\"tools\":[{\"googleSearch\":{}}],\"generationConfig\":{\"maxOutputTokens\":260,\"temperature\":0.4}}";

  size_t pLen = prefix.length();
  size_t bLen = hasAudio ? strlen(b64Data) : 0;
  size_t sLen = suffix.length();
  size_t totalLen = pLen + bLen + sLen;

  // Build full JSON payload in 8MB PSRAM instead of internal SRAM
  uint8_t* payload = (uint8_t*)ps_malloc(totalLen + 1);
  if (!payload) payload = (uint8_t*)malloc(totalLen + 1);

  int code = -1;
  String res = "";
  if (payload) {
    memcpy(payload, prefix.c_str(), pLen);
    if (hasAudio) memcpy(payload + pLen, b64Data, bLen);
    memcpy(payload + pLen + bLen, suffix.c_str(), sLen);
    payload[totalLen] = '\0';

    // Free small Strings before POST
    prefix = ""; suffix = ""; sys = ""; histCtx = "";

    code = https.POST(payload, totalLen);
    if (code > 0) res = https.getString();
    free(payload);
  }
  https.end();

  if (code == 200) {
    String reply = extractFinalReply(res);
    if (reply.length() < 2) reply = "Dobara boliye!";
    String low = reply; low.toLowerCase();
    if (low.indexOf("gate open") >= 0 || low.indexOf("darwaza khol") >= 0) setGateState(true);
    if (low.indexOf("gate close") >= 0 || low.indexOf("darwaza band") >= 0) setGateState(false);

    pushChatHistory("Datuliya: " + reply);
    Serial2.println(String(CMD_MEM_SAVE) + reply);
    setFaceState(1, "DATULIYA JAWAB", ST77XX_GREEN, reply, true);
    setMatrixSmile(matrix.Color(0, 255, 0));
    playTone(780, 90); vTaskDelay(pdMS_TO_TICKS(30)); playTone(1040, 120);
    if (low.indexOf("aage") >= 0 || low.indexOf("forward") >= 0) Serial1.println(CMD_MOVE_FWD);
else if (low.indexOf("peeche") >= 0 || low.indexOf("back") >= 0) Serial1.println(CMD_MOVE_BACK);
else if (low.indexOf("baayein") >= 0 || low.indexOf("left") >= 0) Serial1.println(CMD_MOVE_LEFT);
else if (low.indexOf("daayein") >= 0 || low.indexOf("right") >= 0) Serial1.println(CMD_MOVE_RIGHT);
else if (low.indexOf("ruk") >= 0 || low.indexOf("stop") >= 0) Serial1.println(CMD_MOVE_STOP);
speakDonaldDuck(reply);
    
    setFaceState(1, "DATULIYA JAWAB", ST77XX_GREEN, reply, false);
    followUpUntil = millis() + 8000;
  } else {
    String errDetail = extractFinalReply(res);
    if (errDetail.length() < 2) errDetail = "HTTP " + String(code);
    else errDetail = "E" + String(code) + ": " + errDetail;
    setFaceState(2, "API ERR!", ST77XX_RED, errDetail, false);
    playTone(200, 250); followUpUntil = 0;
  }
}

void listenAndAsk() {
  if (geminiKey.length() < 8) {
    setFaceState(2, "SET API KEY!", ST77XX_RED, "Chrome: http://" + WiFi.localIP().toString() + " me Key dalein!", false);
    playTone(300, 300); return;
  }
  isBusyAudio = true;
  setFaceState(3, "SUN RAHA HU...", ST77XX_RED, "Boliye! Main sun raha hu...", true);
  setMatrixSmile(matrix.Color(255, 60, 0)); playTone(880, 110);

  size_t dataBytes = NUM_SAMPLES * 2, wavSize = 44 + dataBytes;
  uint8_t* wav = (uint8_t*)ps_malloc(wavSize); if (!wav) wav = (uint8_t*)malloc(wavSize);
  if (!wav) { isBusyAudio = false; return; }

  uint32_t sr = SAMPLE_RATE, br = sr * 2, cs = 36 + dataBytes, sc1 = 16; uint16_t af = 1, nc = 1, ba = 2, bps = 16;
  memcpy(wav, "RIFF", 4); memcpy(wav+4, &cs, 4); memcpy(wav+8, "WAVEfmt ", 8);
  memcpy(wav+16, &sc1, 4); memcpy(wav+20, &af, 2); memcpy(wav+22, &nc, 2);
  memcpy(wav+24, &sr, 4); memcpy(wav+28, &br, 4); memcpy(wav+32, &ba, 2);
  memcpy(wav+34, &bps, 2); memcpy(wav+36, "data", 4); memcpy(wav+40, &dataBytes, 4);

  int16_t* pcm = (int16_t*)(wav + 44); uint32_t stepUs = 1000000 / SAMPLE_RATE;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    uint32_t t0 = micros();
    pcm[i] = (int16_t)constrain((analogRead(S3_MIC_PIN) - 2048) * 16, -32768, 32767);
    while (micros() - t0 < stepUs);
  }
  playTone(620, 90);
  setFaceState(0, "SOCH RAHA HU...", ST77XX_YELLOW, "Live data la raha hu...", false);

  size_t b64Max = ((wavSize + 2) / 3) * 4 + 8;
  char* b64 = (char*)ps_malloc(b64Max); if (!b64) b64 = (char*)malloc(b64Max);
  size_t b64Len = 0; mbedtls_base64_encode((unsigned char*)b64, b64Max, &b64Len, wav, wavSize);
  b64[b64Len] = '\0'; free(wav);

  pushChatHistory("User ne sawal poochha");
  sendToGemini("Audio suno aur live search aur pichhli baatcheet ke aadhar par jawab do.", "audio/wav", b64);
  free(b64);
  isBusyAudio = false;
}

void handleCamSerial() {
  if (!Serial2.available()) return;
  String hdr = Serial2.readStringUntil('\n'); hdr.trim();

  if (hdr.startsWith("SD_LIST:")) {
    sdAudioFiles = hdr.substring(8);
  } else if (hdr.startsWith("VISION_B64:")) {
    int len = hdr.substring(11).toInt();
    if (len > 50 && len < 60000) {
      char* img = (char*)ps_malloc(len + 10); if (!img) img = (char*)malloc(len + 10);
      if (img) {
        int idx = 0; unsigned long t0 = millis();
        while (idx < len && (millis() - t0 < 4000)) { if (Serial2.available()) img[idx++] = (char)Serial2.read(); else vTaskDelay(1); }
        img[idx] = '\0';
        setFaceState(0, "VISION AI...", ST77XX_YELLOW, "Tasveer samajh raha hu...", false);
        sendToGemini("Is tasveer me kya dikh raha hai? Hinglish me 15 words me batao.", "image/jpeg", img);
        free(img);
      }
    }
  } else if (hdr.startsWith("AUDIO_WAV_STREAM:")) {
    isBusyAudio = true;
    long rem = hdr.substring(17).toInt() - 44;
    uint8_t skip[44]; Serial2.readBytes(skip, 44);
    setFaceState(1, "SD MUSIC PLAY", ST77XX_CYAN, "SD Card se gaana baj raha hai!", true);
    Serial1.println(String(CMD_VU_LEVEL) + "4");

    uint8_t buf[512]; int16_t st[256]; size_t wr; unsigned long lastD = millis(); int eqTick = 0;
    while (rem > 0 && (millis() - lastD < 2000)) {
      if (Serial2.available()) {
        int r = Serial2.readBytes(buf, min((long)sizeof(buf), rem));
        if (r > 0) {
          lastD = millis(); rem -= r; int smp = r / 2; int16_t* m = (int16_t*)buf;
          for (int i = 0; i < smp && i < 128; i++) { st[i*2] = m[i]; st[i*2+1] = m[i]; }
          i2s_write(I2S_NUM_0, st, smp * 4, &wr, portMAX_DELAY);
          if (++eqTick % 6 == 0) setMatrixEqualizer(random(2, 6));
        }
      } else vTaskDelay(1);
      s3Server.handleClient();
    }
    Serial1.println(String(CMD_VU_LEVEL) + "0");
    setMatrixHeart();
    setFaceState(1, "DATULIYA 02", ST77XX_CYAN, "Gaana poora hua!", false);
    isBusyAudio = false;
  }
}

void aiNetworkTask(void* pvParameters) {
  for (;;) {
    ArduinoOTA.handle();
    s3Server.handleClient();
    handleCamSerial();

    if (triggerAbcReq) { triggerAbcReq = false; isBusyAudio = true; playKidsABC(); isBusyAudio = false; }
    if (trigger123Req) { trigger123Req = false; isBusyAudio = true; playKids123(); isBusyAudio = false; }
    if (triggerVoiceReq) { triggerVoiceReq = false; listenAndAsk(); lastAutoMove = millis(); }

    vTaskDelay(pdMS_TO_TICKS(15));
  }
}

void faceSensorTask(void* pvParameters) {
  int lastDrawnEmo = -1;
  bool lastDrawnBlink = false;
  bool lastDrawnMouth = false;

  for (;;) {
    if (millis() - lastDhtRead > 10000) {
      lastDhtRead = millis();
    readRoomTemperature();


    long dist = 100;
      
    if (dist > 2 && dist < 18) {
      Serial1.println(CMD_MOVE_STOP);
      setFaceState(2, "RUKO! DIWAR HAI", ST77XX_RED, "Saamne kuch hai!", false);
      renderCurrentFace();
      if (!isBusyAudio) playTone(500, 90);
      vTaskDelay(pdMS_TO_TICKS(350));
    }

    if (mpuConnected && checkRobotTilted()) {
      setFaceState(2, "GIR RAHA HU!", ST77XX_ORANGE, "Bachao! Seedha pakdo!", true);
      renderCurrentFace();
      if (!isBusyAudio) playTone(1100, 120);
      vTaskDelay(pdMS_TO_TICKS(450));
    }

    if (millis() - lastEyeAnim > 3200) {
      lastEyeAnim = millis();
      isBlinking = true;
      if (!isBusyAudio && millis() > followUpUntil) {
        int emo = (animStyle == 2) ? 1 : (animStyle == 3 ? 4 : 0);
        String ipStr = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "No WiFi";
        setFaceState(emo, "DATULIYA 02", ST77XX_CYAN, "IP:" + ipStr + " | " + String(roomTemp, 0) + "C", false);
      }
      renderCurrentFace();
      vTaskDelay(pdMS_TO_TICKS(110));
      isBlinking = false;
      eyeLookOffset = (animStyle == 0) ? random(-8, 9) : 0;
      renderCurrentFace();
      lastDrawnEmo = uiEmotion; lastDrawnBlink = isBlinking; lastDrawnMouth = uiMouthOpen;
    } else if (uiEmotion != lastDrawnEmo || isBlinking != lastDrawnBlink || uiMouthOpen != lastDrawnMouth || (uiTag + "|" + uiMsg) != lastMsgDrawn) {
      renderCurrentFace();
      lastDrawnEmo = uiEmotion; lastDrawnBlink = isBlinking; lastDrawnMouth = uiMouthOpen;
    }

    int sMax = 0, sMin = 4095; unsigned long t0 = millis();
    while (millis() - t0 < 40) { int v = analogRead(S3_MIC_PIN); if (v > sMax) sMax = v; if (v < sMin) sMin = v; }
    int lvl = sMax - sMin;

    int vu = map(constrain(lvl, 0, 2000), 0, 2000, 0, 4);
    if (vu != lastVuSent) { Serial1.println(String(CMD_VU_LEVEL) + String(vu)); lastVuSent = vu; if (vu > 1 && !isBusyAudio) setMatrixEqualizer(vu + 2); }

    if (xSemaphoreTake(tftMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
      int barW = map(constrain(lvl, 0, 2200), 0, 2200, 2, 148);
      tft.fillRect(6, 121, 148, 5, ST77XX_BLACK); tft.fillRect(6, 121, barW, 5, ST77XX_YELLOW);
      xSemaphoreGive(tftMutex);
    }

    if (!isBusyAudio && !triggerVoiceReq) {
      bool hT = (touchRead(S3_TOUCH_HEAD) > headTouchTh), bT = (touchRead(S3_TOUCH_BODY) > bodyTouchTh), vT = (touchRead(S3_TOUCH_VISION) > visionTouchTh);
      int actTh = (millis() < followUpUntil) ? (micBaseline + (micSensitivity / 2)) : (micBaseline + micSensitivity);

      if (vT) {
        setFaceState(3, "VISION TOUCH!", ST77XX_MAGENTA, "Camera se dekh raha hu...", false);
        Serial2.println("CAM:VISION_AI"); vTaskDelay(pdMS_TO_TICKS(900));
      } else if (bT) {
        setFaceState(1, "GUDGUDI!", ST77XX_MAGENTA, "Haha! Gudgudi hui!", true);
        setMatrixHeart(); playTone(950, 80); vTaskDelay(pdMS_TO_TICKS(30)); playTone(1200, 100);
        moveBothArms(150, 1, 1, 2); moveBothArms(150, -1, -1, 2);
        lastAutoMove = millis();
      } else if (lvl > actTh || hT) {
        triggerVoiceReq = true;
      } else if (animStyle == 0 && millis() > followUpUntil && (millis() - lastAutoMove > nextAutoInt)) {
        doAutonomousNakhre();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(45));
  }
}
}
void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, S3_NODE_RX, S3_NODE_TX);
  Serial2.begin(115200, SERIAL_8N1, S3_CAM_RX, S3_CAM_TX);
  tftMutex = xSemaphoreCreateMutex();

  prefs.begin("datuliya", false);
  wifiSsid = prefs.getString("ssid", wifiSsid); wifiPass = prefs.getString("pass", wifiPass);
  geminiKey = prefs.getString("apikey", ""); customApiUrl = prefs.getString("apiurl", "");
  micSensitivity = prefs.getInt("mic", 850);
  eyeTheme = prefs.getInt("color", 0); animStyle = prefs.getInt("anim", 0);
  gfxBrightness = prefs.getInt("bright", 120);
  btEnabled = prefs.getBool("bt", false);
  btName = prefs.getString("btname", "Datuliya-AI-02");
  gateOpenAngle = prefs.getInt("gopen", 150); gateCloseAngle = prefs.getInt("gclose", 90);
  gateOpenUrl = prefs.getString("gopenurl", ""); gateCloseUrl = prefs.getString("gcloseurl", "");

  analogReadResolution(12);
  spiTFT.begin(S3_TFT_SCLK, -1, S3_TFT_MOSI, S3_TFT_CS);
  tft.initR(INITR_BLACKTAB); tft.setRotation(1); tft.fillScreen(ST77XX_BLACK);

  matrix.begin(); matrix.setBrightness(gfxBrightness);
  neckServo.attach(S3_NECK_SERVO); neckServo.write(gateCloseAngle);
  setupSteppers(); setupI2SSpeaker(); setupSensors();
  mpuConnected = detectMPU6050();
  applyBluetoothState();

  setFaceState(1, "NAMASTE!", ST77XX_GREEN, "Namaste Datuliya baby!", true);
  renderCurrentFace(); setMatrixHeart(); playTone(523, 120); delay(30); playTone(1046, 200);

  setFaceState(0, "WIFI...", ST77XX_YELLOW, "Hotspot se jud raha hu...", false);
  renderCurrentFace();
  WiFi.mode(WIFI_STA); WiFi.setSleep(false); WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 25) { delay(400); tries++; }

  if (WiFi.status() == WL_CONNECTED) {
    configTime(19800, 0, "pool.ntp.org", "google.com");
    MDNS.begin("datuliya02");
    setupWebServer();
    ArduinoOTA.setHostname("datuliya02-s3");
    ArduinoOTA.begin();
  }

  int sMax = 0, sMin = 4095; unsigned long t0 = millis();
  while (millis() - t0 < 400) { int v = analogRead(S3_MIC_PIN); if (v > sMax) sMax = v; if (v < sMin) sMin = v; }
  micBaseline = sMax - sMin;

  long sH = 0, sB = 0, sV = 0;
  for (int i = 0; i < 20; i++) { sH += touchRead(S3_TOUCH_HEAD); sB += touchRead(S3_TOUCH_BODY); sV += touchRead(S3_TOUCH_VISION); delay(10); }
  headTouchTh = (sH/20) + 15000; bodyTouchTh = (sB/20) + 15000; visionTouchTh = (sV/20) + 15000;

  Serial2.println("CAM:GET_LIST");
  String rMsg = (WiFi.status() != WL_CONNECTED) ? "WiFi Not Found!" : ((geminiKey.length() < 8) ? ("Set Key: http://" + WiFi.localIP().toString()) : ("IP: " + WiFi.localIP().toString() + " | Ready!"));
  setMatrixSmile(matrix.Color(0, 200, 255));
  setFaceState(1, "READY!", ST77XX_CYAN, rMsg, false);
  renderCurrentFace();

  xTaskCreatePinnedToCore(aiNetworkTask, "AI_Net_Core0", 16384, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(faceSensorTask, "Face_Sens_Core1", 8192, NULL, 1, NULL, 1);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
// ==================== FREERTOS PART 2 END ====================





