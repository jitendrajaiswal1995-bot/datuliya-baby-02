#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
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

// Default Wi-Fi (Settings se bhi badal sakte hain)
String wifiSsid     = "realme narzo 60 X";
String wifiPass     = "987654321";
String geminiKey    = "AQ.Ab8RN6IIg02MxsI4ahMSt7e1xpBuzT5v8ApLqRL1KL9rvvoKDQ"; // Mobile Settings Page se dalein

// Live Adjustable Settings (Saved permanently in Flash)
int micSensitivity  = 850;    // Lower = Zyada Sensitive (200 to 2500)
int eyeTheme        = 0;      // 0=Emo Cyan, 1=Neon Pink, 2=Cyber Green, 3=Golden
int animStyle       = 0;      // 0=Auto Nakhre, 1=Cute Blink, 2=Playful Wink, 3=Sleepy

Preferences prefs;
WebServer s3Server(80);

SPIClass spiTFT(FSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&spiTFT, S3_TFT_CS, S3_TFT_DC, S3_TFT_RST);
Adafruit_NeoPixel matrix(S3_MATRIX_COUNT, S3_MATRIX_PIN, NEO_GRB + NEO_KHZ800);
Servo neckServo;

#define SAMPLE_RATE   8000
#define NUM_SAMPLES   16000

int micBaseline        = 400;
int headTouchThreshold = 60000;
int bodyTouchThreshold = 60000;
int lastVuSent         = -1;

String chatHistory[4];
int chatIdx = 0;
String learnedProfile = "Baby ki umar 1.4 saal hai. Naam Datuliya hai.";

unsigned long lastAutoMoveTime = 0;
unsigned long nextAutoInterval = 9000;
unsigned long lastEyeAnimTime  = 0;
int eyeLookOffset              = 0;
bool isBlinking                = false;

const int stepSeq[8][4] = {
  {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
  {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};

// =========================================================
// STEPPER ARMS & I2S AUDIO
// =========================================================
void setupSteppers() {
  int p1[4] = {S3_STEP1_P1, S3_STEP1_P2, S3_STEP1_P3, S3_STEP1_P4};
  int p2[4] = {S3_STEP2_P1, S3_STEP2_P2, S3_STEP2_P3, S3_STEP2_P4};
  for (int i = 0; i < 4; i++) {
    pinMode(p1[i], OUTPUT); digitalWrite(p1[i], LOW);
    pinMode(p2[i], OUTPUT); digitalWrite(p2[i], LOW);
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
  for (int i = 0; i < 4; i++) { digitalWrite(p1[i], LOW); digitalWrite(p2[i], LOW); }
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
    .bck_io_num = S3_I2S_BCLK, .ws_io_num = S3_I2S_LRC,
    .data_out_num = S3_I2S_DIN, .data_in_num = I2S_PIN_NO_CHANGE
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
}

void playTone(int freqHz, int ms) {
  Serial1.println(String(CMD_VU_LEVEL) + "4");
  int samples = (16000 * ms) / 1000;
  int16_t s[2]; size_t w;
  for (int i = 0; i < samples; i++) {
    float v = sin((2.0 * PI * freqHz * i) / 16000.0) * 6500.0;
    s[0] = s[1] = (int16_t)v;
    i2s_write(I2S_NUM_0, s, sizeof(s), &w, portMAX_DELAY);
  }
  Serial1.println(String(CMD_VU_LEVEL) + "0");
}

// =========================================================
// EMO-STYLE ANIMATED FACE & NAKHRE (ROTATION 1)
// =========================================================
uint16_t getEyeColor() {
  if (eyeTheme == 1) return 0xF81F; // Neon Pink
  if (eyeTheme == 2) return 0x07E0; // Cyber Green
  if (eyeTheme == 3) return 0xFFE0; // Golden
  return 0x07FF;                    // Emo Cyan
}

// emotion: 0=Normal, 1=Happy/Love, 2=Nakhre/Annoyed, 3=Listening, 4=Sleepy
void drawEmoFace(int emotion, const char* tag, uint16_t tagCol, const char* msg, bool mouthOpen) {
  tft.fillScreen(ST77XX_BLACK);
  uint16_t eCol = getEyeColor();
  int lx = 36 + eyeLookOffset;
  int rx = 96 + eyeLookOffset;

  if (isBlinking || emotion == 4) {
    // Closed Blink / Sleepy Eyes
    tft.fillRoundRect(lx, 14, 28, 4, 2, eCol);
    tft.fillRoundRect(rx, 14, 28, 4, 2, eCol);
  } else if (emotion == 1) {
    // Happy Arch Eyes (^ ^)
    tft.fillRoundRect(lx, 6, 28, 18, 8, eCol);
    tft.fillCircle(lx + 14, 22, 11, ST77XX_BLACK);
    tft.fillRoundRect(rx, 6, 28, 18, 8, eCol);
    tft.fillCircle(rx + 14, 22, 11, ST77XX_BLACK);
  } else if (emotion == 2) {
    // Emo Nakhre / Attitude Eyes (Half-closed slanted)
    tft.fillRoundRect(lx, 8, 28, 16, 5, eCol);
    tft.fillTriangle(lx - 2, 6, lx + 30, 6, lx + 30, 14, ST77XX_BLACK);
    tft.fillRoundRect(rx, 8, 28, 16, 5, eCol);
    tft.fillTriangle(rx - 2, 6, rx + 30, 6, rx - 2, 14, ST77XX_BLACK);
  } else {
    // Big Glowing Emo Eyes with Sparkle
    int h = (emotion == 3) ? 24 : 20;
    tft.fillRoundRect(lx, 4, 28, h, 7, eCol);
    tft.fillRoundRect(rx, 4, 28, h, 7, eCol);
    tft.fillCircle(lx + 8, 10, 3, ST77XX_WHITE);
    tft.fillCircle(rx + 8, 10, 3, ST77XX_WHITE);
  }

  // Cute Emo Mouth
  if (emotion == 2) {
    tft.drawFastHLine(70, 32, 20, ST77XX_ORANGE); // Nakhre flat mouth
  } else if (mouthOpen) {
    tft.fillRoundRect(68, 27, 24, 11, 5, ST77XX_RED);
    tft.fillRect(75, 28, 4, 3, ST77XX_WHITE);
    tft.fillRect(81, 28, 4, 3, ST77XX_WHITE);
  } else {
    tft.drawCircle(80, 30, 6, eCol);
    tft.fillRect(72, 23, 18, 7, ST77XX_BLACK); // Cute smile curve
  }

  // Status & Message Box
  tft.setTextSize(1);
  tft.setTextColor(tagCol);
  tft.setCursor(6, 43);
  tft.print(tag);
  tft.drawFastHLine(6, 53, 148, 0x3186);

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

void setMatrixHeart() {
  matrix.clear();
  int heart[] = {9,10,12,13, 15,16,17,18,19, 22,23,24,25,26, 30,31,32, 38};
  for (int i : heart) matrix.setPixelColor(i, matrix.Color(255, 0, 80));
  matrix.show();
}

void setMatrixSmile(uint32_t col) {
  matrix.clear();
  int smile[] = {9, 11, 16, 18, 29, 33, 37, 38, 39};
  for (int i : smile) matrix.setPixelColor(i, col);
  matrix.show();
}

// =========================================================
// MOBILE WEB SETTINGS PORTAL (API KEY, MIC & ANIMATIONS)
// =========================================================
void setupSettingsWebServer() {
  s3Server.on("/", HTTP_GET, []() {
    String h = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>";
    h += "<title>Datuliya Settings</title><style>body{font-family:sans-serif;background:#121212;color:#fff;padding:15px;}";
    h += ".box{background:#1f1f1f;padding:15px;border-radius:10px;margin-bottom:15px;}";
    h += "input,select{width:100%;padding:10px;margin:6px 0 12px;border-radius:6px;border:none;box-sizing:border-box;}";
    h += "button{width:100%;background:#00c853;color:#fff;padding:12px;border:none;border-radius:6px;font-size:16px;font-weight:bold;}</style></head><body>";
    h += "<h2>Datuliya Baby 02 Settings</h2>";
    h += "<form method='POST' action='/save'>";

    h += "<div class='box'><h3>1. Gemini API Key</h3>";
    h += "<input type='text' name='apikey' placeholder='Paste Gemini API Key here' value='" + geminiKey + "'></div>";

    h += "<div class='box'><h3>2. Mic Sensitivity (Current: " + String(micSensitivity) + ")</h3>";
    h += "<small>Kam number = Door se awaaz sunega | Zyada number = Paas se sunega</small>";
    h += "<input type='range' name='mic' min='250' max='2200' value='" + String(micSensitivity) + "'></div>";

    h += "<div class='box'><h3>3. Emo Display Animation & Color</h3>";
    h += "<label>Eye Color:</label><select name='color'>";
    h += "<option value='0'" + String(eyeTheme==0?" selected":"") + ">Emo Cyan Blue</option>";
    h += "<option value='1'" + String(eyeTheme==1?" selected":"") + ">Neon Pink</option>";
    h += "<option value='2'" + String(eyeTheme==2?" selected":"") + ">Cyber Green</option>";
    h += "<option value='3'" + String(eyeTheme==3?" selected":"") + ">Golden Yellow</option></select>";

    h += "<label>Animation Style:</label><select name='anim'>";
    h += "<option value='0'" + String(animStyle==0?" selected":"") + ">Full Emo Nakhre (Auto)</option>";
    h += "<option value='1'" + String(animStyle==1?" selected":"") + ">Cute Blinking Only</option>";
    h += "<option value='2'" + String(animStyle==2?" selected":"") + ">Playful Happy Eyes</option>";
    h += "<option value='3'" + String(animStyle==3?" selected":"") + ">Sleepy Baby Mode</option></select></div>";

    h += "<button type='submit'>Save All Settings</button></form></body></html>";
    s3Server.send(200, "text/html", h);
  });

  s3Server.on("/save", HTTP_POST, []() {
    if (s3Server.hasArg("apikey")) {
      String k = s3Server.arg("apikey");
      k.trim();
      if (k.length() > 10) { geminiKey = k; prefs.putString("apikey", geminiKey); }
    }
    if (s3Server.hasArg("mic")) {
      micSensitivity = s3Server.arg("mic").toInt();
      prefs.putInt("mic", micSensitivity);
    }
    if (s3Server.hasArg("color")) {
      eyeTheme = s3Server.arg("color").toInt();
      prefs.putInt("color", eyeTheme);
    }
    if (s3Server.hasArg("anim")) {
      animStyle = s3Server.arg("anim").toInt();
      prefs.putInt("anim", animStyle);
    }
    s3Server.send(200, "text/html", "<h2 style='color:green;font-family:sans-serif;'>Settings Saved! <a href='/'>Back</a></h2>");
    playTone(1046, 150);
  });

  s3Server.begin();
}

// =========================================================
// STARTUP & AUTONOMOUS EMO NAKHRE
// =========================================================
void runNamasteStartup() {
  drawEmoFace(1, "NAMASTE!", ST77XX_GREEN, "Namaste Datuliya baby!", true);
  setMatrixHeart();
  playTone(523, 120); delay(30); playTone(659, 120); delay(30);
  playTone(784, 150); delay(30); playTone(1046, 250);

  neckServo.write(105); delay(200);
  moveBothArms(250, -1, -1, 2); delay(200);
  moveBothArms(500, 1, 1, 2);   delay(300);
  moveBothArms(250, -1, -1, 2);
  neckServo.write(90);
}

void doAutonomousEmoNakhre() {
  int mood = random(1, 6);
  if (mood == 1) {
    // Emo Nakhre (Attitude + Gardan modna)
    drawEmoFace(2, "EMO NAKHRE", ST77XX_ORANGE, "Hmph! Mujhse baat nahi ki!", false);
    neckServo.write(60);
    playTone(400, 120); delay(40); playTone(320, 180);
    delay(1200);
    neckServo.write(90);
  } else if (mood == 2) {
    // Happy Dance
    drawEmoFace(1, "HAPPY MOOD", ST77XX_MAGENTA, "Yay! Datuliya khush hai!", true);
    setMatrixHeart();
    moveBothArms(200, 1, -1, 2);
    moveBothArms(200, -1, 1, 2);
    playTone(880, 90); delay(30); playTone(1100, 120);
  } else if (mood == 3) {
    // Thoda aage ghoomna
    drawEmoFace(0, "EXPLORING...", ST77XX_CYAN, "Chalo thoda ghoomte hain!", false);
    Serial1.println(CMD_MOVE_FWD);
    delay(800);
    Serial1.println(CMD_MOVE_STOP);
  } else {
    // Left-Right curious look
    eyeLookOffset = -8;
    drawEmoFace(0, "CURIOUS...", ST77XX_CYAN, "Kya ho raha hai?", false);
    neckServo.write(70); delay(400);
    eyeLookOffset = 8;
    drawEmoFace(0, "CURIOUS...", ST77XX_CYAN, "Kaun hai wahan?", false);
    neckServo.write(110); delay(400);
    eyeLookOffset = 0;
    neckServo.write(90);
  }
  lastAutoMoveTime = millis();
  nextAutoInterval = random(8000, 16000);
}

// =========================================================
// LIVE GEMINI VOICE CHAT (WITH GOOGLE DNS FIX)
// =========================================================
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
  if (geminiKey.length() < 10) {
    String ipMsg = "Browser me kholein: http://" + WiFi.localIP().toString() + " aur API Key dalein!";
    drawEmoFace(2, "KEY MISSING!", ST77XX_RED, ipMsg.c_str(), false);
    playTone(300, 300);
    delay(3000);
    return;
  }

  drawEmoFace(3, "SUN RAHA HU...", ST77XX_RED, "Boliye! Main sun raha hu...", true);
  setMatrixSmile(matrix.Color(255, 60, 0));
  playTone(880, 110);

  size_t dataBytes = NUM_SAMPLES * 2;
  size_t wavSize   = 44 + dataBytes;
  uint8_t* wav = (uint8_t*)ps_malloc(wavSize);
  if (!wav) wav = (uint8_t*)malloc(wavSize);
  if (!wav) return;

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
  drawEmoFace(0, "SOCH RAHA HU...", ST77XX_YELLOW, "Internet se jawab la raha hu...", false);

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

  String url = "https://googleapis.com" + geminiKey;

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

      drawEmoFace(1, "DATULIYA JAWAB:", ST77XX_GREEN, reply.c_str(), true);
      setMatrixSmile(matrix.Color(0, 255, 0));
      playTone(780, 90); delay(30); playTone(1040, 120);
      for (int w = 0; w < 8; w++) { playTone(450 + (w % 3) * 80, 75); delay(25); }
      drawEmoFace(1, "DATULIYA JAWAB:", ST77XX_GREEN, reply.c_str(), false);
    } else {
      String err = "HTTP " + String(code) + " (Check Key/Net)";
      drawEmoFace(2, "API ERR:", ST77XX_RED, err.c_str(), false);
      playTone(280, 250);
    }
  } else {
    free(b64);
    drawEmoFace(2, "NET ERR:", ST77XX_RED, "Internet DNS failed", false);
  }
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, S3_NODE_RX, S3_NODE_TX);
  Serial2.begin(115200, SERIAL_8N1, S3_CAM_RX, S3_CAM_TX);

  // Saved Settings Load Karein
  prefs.begin("datuliya", false);
  geminiKey      = prefs.getString("apikey", "");
  micSensitivity = prefs.getInt("mic", 850);
  eyeTheme       = prefs.getInt("color", 0);
  animStyle      = prefs.getInt("anim", 0);

  analogReadResolution(12);
  spiTFT.begin(S3_TFT_SCLK, -1, S3_TFT_MOSI, S3_TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);

  matrix.begin();
  matrix.setBrightness(255);
  neckServo.attach(S3_NECK_SERVO);
  neckServo.write(90);
  setupSteppers();
  setupI2SSpeaker();

  runNamasteStartup();

  drawEmoFace(0, "WIFI CONNECT...", ST77XX_YELLOW, "Hotspot se jud raha hu...", false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  while (WiFi.status() != WL_CONNECTED) delay(400);

  // FIX: No Data Use / DNS Issue ko theek karne ke liye Google DNS force karein
  IPAddress ip = WiFi.localIP();
  IPAddress gw = WiFi.gatewayIP();
  IPAddress sn = WiFi.subnetMask();
  WiFi.config(ip, gw, sn, IPAddress(8, 8, 8, 8), IPAddress(8, 8, 4, 4));
  WiFi.setTxPower(WIFI_POWER_19_5dBm);

  configTime(19800, 0, "pool.ntp.org", "google.com");
  MDNS.begin("datuliya02");
  setupSettingsWebServer();

  ArduinoOTA.setHostname("datuliya02-s3");
  ArduinoOTA.begin();

  // Mic Baseline Calibration
  int sMax = 0, sMin = 4095;
  unsigned long t0 = millis();
  while (millis() - t0 < 400) {
    int v = analogRead(S3_MIC_PIN);
    if (v > sMax) sMax = v;
    if (v < sMin) sMin = v;
  }
  micBaseline = (sMax - sMin);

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

  String readyMsg = "IP: " + ip.toString() + " | Boliye ya chhuo!";
  setMatrixSmile(matrix.Color(0, 200, 255));
  drawEmoFace(1, "READY!", ST77XX_CYAN, readyMsg.c_str(), false);
}

void loop() {
  ArduinoOTA.handle();
  s3Server.handleClient();

  // Live Emo Blinking Animation every 3.5 seconds
  if (millis() - lastEyeAnimTime > 3500) {
    lastEyeAnimTime = millis();
    isBlinking = true;
    int emo = (animStyle == 2) ? 1 : (animStyle == 3 ? 4 : 0);
    String ipTxt = "IP: " + WiFi.localIP().toString();
    drawEmoFace(emo, "DATULIYA 02", ST77XX_CYAN, ipTxt.c_str(), false);
    delay(140);
    isBlinking = false;
    eyeLookOffset = (animStyle == 0) ? random(-6, 7) : 0;
    drawEmoFace(emo, "DATULIYA 02", ST77XX_CYAN, ipTxt.c_str(), false);
  }

  int sMax = 0, sMin = 4095;
  unsigned long t0 = millis();
  while (millis() - t0 < 50) {
    int v = analogRead(S3_MIC_PIN);
    if (v > sMax) sMax = v;
    if (v < sMin) sMin = v;
  }
  int lvl = sMax - sMin;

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
    drawEmoFace(1, "GUDGUDI!", ST77XX_MAGENTA, "Haha! Datuliya ko gudgudi hui!", true);
    setMatrixHeart();
    playTone(950, 80); delay(30); playTone(1200, 100);
    moveBothArms(150, 1, 1, 2);
    moveBothArms(150, -1, -1, 2);
    delay(800);
    lastAutoMoveTime = millis();
  } else if (lvl > (micBaseline + micSensitivity) || headTouched) {
    listenAndAsk();
    lastAutoMoveTime = millis();
    delay(1000);
  } else if (animStyle == 0 && (millis() - lastAutoMoveTime > nextAutoInterval)) {
    doAutonomousEmoNakhre();
  }

  delay(40);
}
