#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_NeoPixel.h>
#include <ESP32Servo.h>
#include <driver/i2s.h>
#include <mbedtls/base64.h>
#include <ArduinoOTA.h>
#include <time.h>
#include <math.h>
#include "SerialProtocol.h"

const char* WIFI_SSID     = "realme narzo 60 X";
const char* WIFI_PASSWORD = "987654321";
const char* GEMINI_KEY    = "AQ.Ab8RN6IIg02MxsI4ahMSt7e1xpBuzT5v8ApLqRL1KL9rvvoKDQ";

SPIClass spiTFT(FSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&spiTFT, S3_TFT_CS, S3_TFT_DC, S3_TFT_RST);
Adafruit_NeoPixel matrix(S3_MATRIX_COUNT, S3_MATRIX_PIN, NEO_GRB + NEO_KHZ800);
Servo neckServo;

#define SAMPLE_RATE   8000
#define NUM_SAMPLES   16000

int micThreshold       = 1200;
int headTouchThreshold = 60000;
int bodyTouchThreshold = 60000;
int lastVuSent         = -1;

String chatHistory[4];
int chatIdx = 0;
String learnedProfile = "Baby ki umar 1.4 saal hai. Naam Datuliya hai.";

unsigned long lastAutoMoveTime = 0;
unsigned long nextAutoInterval = 8000;

const int stepSeq[8][4] = {
  {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
  {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};

void setupSteppers() {
  int p1[4] = {S3_STEP1_P1, S3_STEP1_P2, S3_STEP1_P3, S3_STEP1_P4};
  int p2[4] = {S3_STEP2_P1, S3_STEP2_P2, S3_STEP2_P3, S3_STEP2_P4};
  for (int i = 0; i < 4; i++) {
    pinMode(p1[i], OUTPUT); digitalWrite(p1[i], LOW);
    pinMode(p2[i], OUTPUT); digitalWrite(p2[i], LOW);
  }
}

void releaseSteppers() {
  int p1[4] = {S3_STEP1_P1, S3_STEP1_P2, S3_STEP1_P3, S3_STEP1_P4};
  int p2[4] = {S3_STEP2_P1, S3_STEP2_P2, S3_STEP2_P3, S3_STEP2_P4};
  for (int i = 0; i < 4; i++) {
    digitalWrite(p1[i], LOW);
    digitalWrite(p2[i], LOW);
  }
}

void moveBothArms(int steps, int dir1, int dir2, int speedMs = 2) {
  int p1[4] = {S3_STEP1_P1, S3_STEP1_P2, S3_STEP1_P3, S3_STEP1_P4};
  int p2[4] = {S3_STEP2_P1, S3_STEP2_P2, S3_STEP2_P3, S3_STEP2_P4};
  static int idx1 = 0, idx2 = 0;
  for (int s = 0; s < steps; s++) {
    if (dir1 != 0) {
      idx1 = (idx1 + dir1 + 8) % 8;
      for (int i = 0; i < 4; i++) digitalWrite(p1[i], stepSeq[idx1][i]);
    }
    if (dir2 != 0) {
      idx2 = (idx2 + dir2 + 8) % 8;
      for (int i = 0; i < 4; i++) digitalWrite(p2[i], stepSeq[idx2][i]);
    }
    delay(speedMs);
  }
  releaseSteppers();
}

void setupI2SSpeaker() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true
  };
  i2s_pin_config_t pins = {
    .bck_io_num = S3_I2S_BCLK,
    .ws_io_num = S3_I2S_LRC,
    .data_out_num = S3_I2S_DIN,
    .data_in_num = I2S_PIN_NO_CHANGE
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
}

void playTone(int freqHz, int ms) {
  Serial1.println(String(CMD_VU_LEVEL) + "4"); // Speaker active -> Mid VU high
  int samples = (16000 * ms) / 1000;
  int16_t s[2];
  size_t w;
  for (int i = 0; i < samples; i++) {
    float v = sin((2.0 * PI * freqHz * i) / 16000.0) * 6500.0;
    s[0] = (int16_t)v;
    s[1] = (int16_t)v;
    i2s_write(I2S_NUM_0, s, sizeof(s), &w, portMAX_DELAY);
  }
  Serial1.println(String(CMD_VU_LEVEL) + "0");
}

void setMatrixSmile(uint32_t color) {
  matrix.clear();
  int smile[] = {9, 11, 16, 18, 29, 33, 37, 38, 39};
  for (int i : smile) matrix.setPixelColor(i, color);
  matrix.show();
}

void setMatrixHeart() {
  matrix.clear();
  int heart[] = {9,10,12,13, 15,16,17,18,19, 22,23,24,25,26, 30,31,32, 38};
  for (int i : heart) matrix.setPixelColor(i, matrix.Color(255, 0, 80));
  matrix.show();
}

void drawScreen(const char* tag, uint16_t col, const char* msg, bool mouthOpen) {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRoundRect(42, 4, 22, 20, 6, ST77XX_CYAN);
  tft.fillRoundRect(96, 4, 22, 20, 6, ST77XX_CYAN);
  tft.fillCircle(49, 10, 3, ST77XX_WHITE);
  tft.fillCircle(103, 10, 3, ST77XX_WHITE);

  tft.fillRoundRect(66, 28, 28, mouthOpen ? 12 : 8, 4, ST77XX_RED);
  tft.fillRect(74, 29, 4, 4, ST77XX_WHITE);
  tft.fillRect(82, 29, 4, 4, ST77XX_WHITE);

  tft.setTextSize(1);
  tft.setTextColor(col);
  tft.setCursor(6, 43);
  tft.print(tag);
  tft.drawFastHLine(6, 53, 148, 0x4208);

  tft.setTextColor(ST77XX_WHITE);
  int cx = 6, cy = 57;
  tft.setCursor(cx, cy);
  for (int i = 0; msg[i] != '\0'; i++) {
    if (msg[i] == '\n' || cx + 6 > 154) {
      cx = 6; cy += 10;
      if (cy > 116) break;
      tft.setCursor(cx, cy);
      if (msg[i] == ' ' || msg[i] == '\n') continue;
    }
    tft.print(msg[i]);
    cx += 6;
  }
}

void runNamasteStartup() {
  drawScreen("NAMASTE!", ST77XX_GREEN, "Namaste Datuliya baby!", true);
  setMatrixHeart();
  Serial1.println(CMD_LED_NORMAL);

  playTone(523, 120); delay(30);
  playTone(659, 120); delay(30);
  playTone(784, 150); delay(30);
  playTone(1046, 250);

  neckServo.write(105);
  delay(200);
  moveBothArms(250, -1, -1, 2); // Niche
  delay(250);
  moveBothArms(500, 1, 1, 2);   // Upar
  delay(350);
  moveBothArms(250, -1, -1, 2); // Niche
  neckServo.write(90);

  drawScreen("NAMASTE!", ST77XX_CYAN, "Namaste Datuliya baby!", false);
  delay(800);
}

void doAutonomousMoodMove() {
  int mood = random(1, 6);
  if (mood == 1) {
    drawScreen("PLAYFUL MOOD", ST77XX_MAGENTA, "Datuliya khel raha hai!", true);
    setMatrixSmile(matrix.Color(0, 255, 180));
    neckServo.write(70);
    moveBothArms(220, 1, 0, 2);
    playTone(900, 90);
    moveBothArms(220, -1, 0, 2);
    neckServo.write(90);
  } else if (mood == 2) {
    drawScreen("EXPLORING...", ST77XX_CYAN, "Chalo thoda ghoomte hain!", false);
    Serial1.println(CMD_MOVE_FWD);
    delay(900);
    Serial1.println(CMD_MOVE_STOP);
  } else if (mood == 3) {
    neckServo.write(65); delay(300);
    neckServo.write(115); delay(300);
    neckServo.write(90);
    playTone(750, 80); delay(40); playTone(950, 100);
  } else if (mood == 4) {
    setMatrixHeart();
    moveBothArms(180, 1, -1, 2);
    moveBothArms(180, -1, 1, 2);
  } else {
    Serial1.println(random(0, 2) == 0 ? CMD_MOVE_LEFT : CMD_MOVE_RIGHT);
    delay(600);
    Serial1.println(CMD_MOVE_STOP);
  }
  lastAutoMoveTime = millis();
  nextAutoInterval = random(7000, 15000);
}

String getLiveDateTimeIST() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 500)) return "Sunday, 13 December 2026 (IST)";
  char buf[64];
  strftime(buf, sizeof(buf), "%A, %d %B %Y, %I:%M %p IST", &timeinfo);
  return String(buf);
}

String extractFinalReply(String json) {
  int lastK = -1, searchFrom = 0;
  while (true) {
    int found = json.indexOf("\"text\"", searchFrom);
    if (found < 0) break;
    lastK = found;
    searchFrom = found + 6;
  }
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

void listenAndAsk() {
  drawScreen("LISTENING (2s)...", ST77XX_RED, "Boliye! Main sun raha hu...", true);
  setMatrixSmile(matrix.Color(255, 50, 0));
  playTone(880, 110);

  size_t dataBytes = NUM_SAMPLES * 2;
  size_t wavSize   = 44 + dataBytes;
  uint8_t* wav = (uint8_t*)ps_malloc(wavSize);
  if (!wav) wav = (uint8_t*)malloc(wavSize);
  if (!wav) { drawScreen("RAM ERR", ST77XX_RED, "Memory low", false); return; }

  uint32_t sr = SAMPLE_RATE, br = sr * 2, cs = 36 + dataBytes, sc1 = 16;
  uint16_t af = 1, nc = 1, ba = 2, bps = 16;
  memcpy(wav, "RIFF", 4); memcpy(wav + 4, &cs, 4); memcpy(wav + 8, "WAVEfmt ", 8);
  memcpy(wav + 16, &sc1, 4); memcpy(wav + 20, &af, 2); memcpy(wav + 22, &nc, 2);
  memcpy(wav + 24, &sr, 4); memcpy(wav + 28, &br, 4); memcpy(wav + 32, &ba, 2);
  memcpy(wav + 34, &bps, 2); memcpy(wav + 36, "data", 4); memcpy(wav + 40, &dataBytes, 4);

  int16_t* pcm = (int16_t*)(wav + 44);
  uint32_t stepUs = 1000000 / SAMPLE_RATE;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    uint32_t t0 = micros();
    int32_t v = (analogRead(S3_MIC_PIN) - 2048) * 16;
    pcm[i] = (int16_t)constrain(v, -32768, 32767);
    while (micros() - t0 < stepUs);
  }

  playTone(620, 90);
  drawScreen("THINKING...", ST77XX_YELLOW, "Live search aur memory check...", false);

  size_t b64Max = ((wavSize + 2) / 3) * 4 + 8;
  char* b64 = (char*)ps_malloc(b64Max);
  if (!b64) b64 = (char*)malloc(b64Max);
  size_t b64Len = 0;
  mbedtls_base64_encode((unsigned char*)b64, b64Max, &b64Len, wav, wavSize);
  b64[b64Len] = '\0';
  free(wav);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient https;

  String url = String("https://googleapis.com") + String(GEMINI_KEY);

  if (https.begin(client, url)) {
    https.addHeader("Content-Type", "application/json");
    https.setTimeout(20000);

    String historyText = "";
    for (int i = 0; i < 4; i++) {
      if (chatHistory[i].length() > 0) historyText += chatHistory[i] + " | ";
    }

    String sysPrompt = "Tum Datuliya AI Robot ho (1.4 saal ke baby aur family ke liye). ";
    sysPrompt += "Aaj ki sahi tareekh aur samay: " + getLiveDateTimeIST() + ". ";
    sysPrompt += "Yaad rakhi gayi baatein: " + learnedProfile + " ";
    if (historyText.length() > 0) sysPrompt += "Pichhli baat: " + historyText + " ";
    sysPrompt += "Is audio sawal ko suno. Agar live rate, news ya fact poochha hai toh Google Search se aaj ka sahi rate/jawab batao. Hinglish me chhota aur seedha jawab do (max 18 words).";

    String body = "{\"contents\":[{\"parts\":[{\"text\":\"" + sysPrompt + "\"},{\"inlineData\":{\"mimeType\":\"audio/wav\",\"data\":\"";
    body += b64;
    body += "\"}}]}],\"tools\":[{\"googleSearch\":{}}],\"generationConfig\":{\"maxOutputTokens\":250}}";
    free(b64);

    int code = https.POST(body);
    String res = https.getString();
    https.end();

    if (code == 200) {
      String reply = extractFinalReply(res);
      if (reply.length() < 2) reply = "Dobara boliye!";

      chatHistory[chatIdx] = "Datuliya ne kaha: " + reply;
      chatIdx = (chatIdx + 1) % 4;
      Serial2.println(String(CMD_MEM_SAVE) + reply);

      drawScreen("DATULIYA JAWAB:", ST77XX_GREEN, reply.c_str(), true);
      setMatrixSmile(matrix.Color(0, 255, 0));
      playTone(780, 90); delay(30); playTone(1040, 120);
      for (int w = 0; w < 8; w++) { playTone(450 + (w % 3) * 80, 75); delay(25); }
      drawScreen("DATULIYA JAWAB:", ST77XX_GREEN, reply.c_str(), false);
    } else {
      String err = "HTTP " + String(code);
      drawScreen("API ERR:", ST77XX_RED, err.c_str(), false);
      playTone(280, 250);
    }
  } else {
    free(b64);
    drawScreen("NET ERR:", ST77XX_RED, "HTTPS failed", false);
  }
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, S3_NODE_RX, S3_NODE_TX);
  Serial2.begin(115200, SERIAL_8N1, S3_CAM_RX, S3_CAM_TX);

  analogReadResolution(12);
  spiTFT.begin(S3_TFT_SCLK, -1, S3_TFT_MOSI, S3_TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);

  matrix.begin();
  matrix.setBrightness(255);
  matrix.clear();
  matrix.show();

  neckServo.attach(S3_NECK_SERVO);
  neckServo.write(90);
  setupSteppers();
  setupI2SSpeaker();

  runNamasteStartup();

  drawScreen("CONNECTING...", ST77XX_YELLOW, "Wi-Fi aur Clock sync...", false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(400);

  configTime(19800, 0, "pool.ntp.org", "google.com");

  ArduinoOTA.setHostname("datuliya02-s3");
  ArduinoOTA.begin();

  int sMax = 0, sMin = 4095;
  unsigned long t0 = millis();
  while (millis() - t0 < 400) {
    int v = analogRead(S3_MIC_PIN);
    if (v > sMax) sMax = v;
    if (v < sMin) sMin = v;
  }
  micThreshold = (sMax - sMin) + 850;

  long sumHead = 0, sumBody = 0;
  for (int i = 0; i < 20; i++) {
    sumHead += touchRead(S3_TOUCH_HEAD);
    sumBody += touchRead(S3_TOUCH_BODY);
    delay(10);
  }
  headTouchThreshold = (sumHead / 20) + 15000;
  bodyTouchThreshold = (sumBody / 20) + 15000;

  randomSeed(analogRead(S3_MIC_PIN));
  lastAutoMoveTime = millis();

  setMatrixSmile(matrix.Color(0, 200, 255));
  drawScreen("READY!", ST77XX_CYAN, "Namaste Datuliya baby!", false);
}

void loop() {
  ArduinoOTA.handle();

  // Forward commands from CAM Web Dashboard to NodeMCU (e.g., VU theme)
  if (Serial2.available()) {
    String camCmd = Serial2.readStringUntil('\n');
    camCmd.trim();
    if (camCmd.startsWith(CMD_VU_THEME) || camCmd.startsWith("LD:") || camCmd.startsWith("MV:")) {
      Serial1.println(camCmd);
    }
  }

  int sMax = 0, sMin = 4095;
  unsigned long t0 = millis();
  while (millis() - t0 < 50) {
    int v = analogRead(S3_MIC_PIN);
    if (v > sMax) sMax = v;
    if (v < sMin) sMin = v;
  }
  int lvl = sMax - sMin;

  // Send live VU level (0..4) to NodeMCU Mid LEDs
  int vu = map(constrain(lvl, 0, 2000), 0, 2000, 0, 4);
  if (vu != lastVuSent) {
    Serial1.println(String(CMD_VU_LEVEL) + String(vu));
    lastVuSent = vu;
  }

  int barW = map(constrain(lvl, 0, 2200), 0, 2200, 2, 148);
  tft.fillRect(6, 121, 148, 5, ST77XX_BLACK);
  tft.fillRect(6, 121, barW, 5, ST77XX_YELLOW);

  bool headTouched = (touchRead(S3_TOUCH_HEAD) > headTouchThreshold);
  bool bodyTouched = (touchRead(S3_TOUCH_BODY) > bodyTouchThreshold);

  if (bodyTouched) {
    drawScreen("GUDGUDI!", ST77XX_MAGENTA, "Haha! Datuliya ko gudgudi hui!", true);
    setMatrixHeart();
    playTone(950, 80); delay(30); playTone(1200, 100);
    moveBothArms(150, 1, 1, 2);
    moveBothArms(150, -1, -1, 2);
    delay(800);
    lastAutoMoveTime = millis();
  } else if (lvl > micThreshold || headTouched) {
    listenAndAsk();
    lastAutoMoveTime = millis();
    delay(1000);
  } else if (millis() - lastAutoMoveTime > nextAutoInterval) {
    doAutonomousMoodMove();
  }

  delay(40);
}
