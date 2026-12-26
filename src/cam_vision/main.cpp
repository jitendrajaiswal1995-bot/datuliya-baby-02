#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <mbedtls/base64.h>
#include "esp_camera.h"
#include "FS.h"
#include "SD_MMC.h"
#include "SerialProtocol.h"

const char* WIFI_SSID     = "realme narzo 60 X";
const char* WIFI_PASSWORD = "987654321";

// AI-Thinker ESP32-CAM Pins
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

WebServer server(80);
File uploadFile;
bool sdReady  = false;
bool camReady = false;

void createBaseFolders() {
  if (!SD_MMC.exists("/photos")) SD_MMC.mkdir("/photos");
  if (!SD_MMC.exists("/memory")) SD_MMC.mkdir("/memory");
  if (!SD_MMC.exists("/audio"))  SD_MMC.mkdir("/audio");
}

void initSDCard() {
  if (SD_MMC.begin("/sdcard", true)) {
    sdReady = true;
    createBaseFolders();
  }
}

void wipeFolderContents(const char* dirPath) {
  File root = SD_MMC.open(dirPath);
  if (!root || !root.isDirectory()) return;
  File file = root.openNextFile();
  while (file) {
    String p = String(dirPath) + "/" + String(file.name());
    int lastSlash = String(file.name()).lastIndexOf('/');
    if (lastSlash >= 0) p = String(dirPath) + "/" + String(file.name()).substring(lastSlash + 1);
    file.close();
    SD_MMC.remove(p);
    file = root.openNextFile();
  }
}

void formatSDCardFolders() {
  if (!sdReady) return;
  wipeFolderContents("/audio");
  wipeFolderContents("/photos");
  wipeFolderContents("/memory");
  createBaseFolders();
}

void initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0; config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM; config.pin_d1 = Y3_GPIO_NUM; config.pin_d2 = Y4_GPIO_NUM; config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM; config.pin_d5 = Y7_GPIO_NUM; config.pin_d6 = Y8_GPIO_NUM; config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM; config.pin_pclk = PCLK_GPIO_NUM; config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM; config.pin_sscb_sda = SIOD_GPIO_NUM; config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM; config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000; config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_QVGA; config.jpeg_quality = 14; config.fb_count = 1;
  if (esp_camera_init(&config) == ESP_OK) camReady = true;
}

String getAudioFileList() {
  if (!sdReady) return "";
  String list = "";
  File root = SD_MMC.open("/audio");
  if (!root) return "";
  File file = root.openNextFile();
  while (file) {
    if (!file.isDirectory()) {
      String fn = String(file.name());
      int slash = fn.lastIndexOf('/');
      if (slash >= 0) fn = fn.substring(slash + 1);
      if (list.length() > 0) list += ",";
      list += fn;
    }
    file = root.openNextFile();
  }
  return list;
}

void streamWavToS3(String fileName) {
  if (!sdReady) return;
  int slash = fileName.lastIndexOf('/');
  if (slash >= 0) fileName = fileName.substring(slash + 1);
  File f = SD_MMC.open("/audio/" + fileName, FILE_READ);
  if (!f) return;

  Serial2.println("AUDIO_WAV_STREAM:" + String(f.size()));
  delay(40);
  uint8_t buf[512];
  while (f.available()) {
    int r = f.read(buf, sizeof(buf));
    if (r > 0) Serial2.write(buf, r);
    delay(15);
  }
  f.close();
}

void captureAndSendVisionToS3() {
  if (!camReady) return;
  camera_fb_t * fb = esp_camera_fb_get();
  if (!fb) return;

  size_t b64Max = ((fb->len + 2) / 3) * 4 + 8;
  char* b64 = (char*)ps_malloc(b64Max);
  if (!b64) b64 = (char*)malloc(b64Max);
  if (b64) {
    size_t b64Len = 0;
    mbedtls_base64_encode((unsigned char*)b64, b64Max, &b64Len, fb->buf, fb->len);
    Serial2.println("VISION_B64:" + String(b64Len));
    delay(25);
    Serial2.write((uint8_t*)b64, b64Len);
    free(b64);
  }
  esp_camera_fb_return(fb);
}

String buildDashboardHTML() {
  String ip = WiFi.localIP().toString();
  uint64_t totalMB = sdReady ? (SD_MMC.totalBytes() / (1024 * 1024)) : 0;
  uint64_t usedMB  = sdReady ? (SD_MMC.usedBytes() / (1024 * 1024)) : 0;

  String h = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>";
  h += "<title>Datuliya CAM & SD Manager</title><style>body{font-family:sans-serif;background:#0f1115;color:#fff;padding:14px;}";
  h += ".card{background:#1b1f27;padding:14px;border-radius:12px;margin-bottom:14px;border:1px solid #2c323f;}";
  h += "h3{margin-top:0;color:#00e5ff;}a.btn,button,input[type=submit]{display:inline-block;background:#00c853;color:#fff;text-decoration:none;border:none;padding:9px 13px;border-radius:7px;font-weight:bold;margin:4px 2px;}";
  h += ".play{background:#2979ff;}.vis{background:#aa00ff;}.del{background:#d50000;}.fmt{background:#ff6d00;}</style></head><body>";
  h += "<h2>Datuliya CAM & SD Manager</h2>";
  h += "<p>IP: <b>" + ip + "</b> | Cam: <b>" + String(camReady ? "OK" : "ERR") + "</b> | SD: <b>" + (sdReady ? (String((unsigned long)usedMB) + "/" + String((unsigned long)totalMB) + " MB") : "NO SD") + "</b></p>";

  // 1. Live Camera & Vision AI
  h += "<div class='card'><h3>1. Vision AI Camera</h3>";
  if (camReady) {
    h += "<img src='/capture' style='width:100%;max-width:320px;border-radius:8px;'><br>";
    h += "<a class='btn vis' href='/ask_vision'>ASK GEMINI VISION AI</a>";
  } else h += "<p style='color:#ff5252;'>Camera sensor error.</p>";
  h += "</div>";

  // 2. Upload Audio to SD
  h += "<div class='card'><h3>2. Upload Song / Bhajan (.wav 16kHz Mono)</h3>";
  h += "<form method='POST' action='/upload_audio' enctype='multipart/form-data'>";
  h += "<input type='file' name='audio' accept='.wav' required><br><br>";
  h += "<input type='submit' value='Upload to SD Card'></form></div>";

  // 3. SD Files Access, Play, Delete & Format
  h += "<div class='card'><h3>3. SD Card Files & Format</h3><ul>";
  if (sdReady) {
    const char* dirs[] = {"/audio", "/photos"};
    for (int d = 0; d < 2; d++) {
      File root = SD_MMC.open(dirs[d]);
      if (!root) continue;
      File file = root.openNextFile();
      while (file) {
        String fn = String(file.name());
        int slash = fn.lastIndexOf('/');
        if (slash >= 0) fn = fn.substring(slash + 1);
        String fullPath = String(dirs[d]) + "/" + fn;
        h += "<li>" + fullPath + " (" + String(file.size() / 1024) + " KB) ";
        if (d == 0) h += "<a class='btn play' href='/play?f=" + fn + "'>PLAY</a> ";
        h += "<a class='btn del' href='/delete?f=" + fullPath + "'>DEL</a></li>";
        file = root.openNextFile();
      }
    }
    h += "</ul><br><a class='btn fmt' href='/format_sd' onclick=\"return confirm('Sabhi SD files delete karke format karein?');\">FORMAT SD CARD</a>";
  } else h += "<li>SD Card not detected (Insert FAT32 SD card).</li></ul>";
  h += "</div>";

  // 4. Learned Memory
  h += "<div class='card'><h3>4. Learned Memory</h3><pre>";
  if (sdReady && SD_MMC.exists("/memory/profile.txt")) {
    File mem = SD_MMC.open("/memory/profile.txt");
    if (mem) { while (mem.available()) h += (char)mem.read(); mem.close(); }
  }
  h += "</pre></div>";

  // 5. Wireless OTA Update
  h += "<div class='card'><h3>5. Wireless Firmware Update (OTA)</h3>";
  h += "<form method='POST' action='/update' enctype='multipart/form-data'>";
  h += "<input type='file' name='firmware' accept='.bin' required><br><br>";
  h += "<input type='submit' value='Update ESP32-CAM'></form></div></body></html>";
  return h;
}

void setupWebRoutes() {
  server.on("/", HTTP_GET, []() { server.send(200, "text/html", buildDashboardHTML()); });

  server.on("/capture", HTTP_GET, []() {
    if (!camReady) { server.send(500, "text/plain", "Cam Not Ready"); return; }
    camera_fb_t * fb = esp_camera_fb_get();
    if (!fb) { server.send(500, "text/plain", "Capture Failed"); return; }
    server.send_P(200, "image/jpeg", (const char *)fb->buf, fb->len);
    esp_camera_fb_return(fb);
  });

  server.on("/ask_vision", HTTP_GET, []() {
    captureAndSendVisionToS3();
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/play", HTTP_GET, []() {
    if (server.hasArg("f")) {
      String fn = server.arg("f");
      server.sendHeader("Location", "/");
      server.send(303);
      streamWavToS3(fn);
      return;
    }
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/delete", HTTP_GET, []() {
    if (sdReady && server.hasArg("f")) {
      String path = server.arg("f");
      if (SD_MMC.exists(path)) SD_MMC.remove(path);
      Serial2.println("SD_LIST:" + getAudioFileList());
    }
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/format_sd", HTTP_GET, []() {
    formatSDCardFolders();
    Serial2.println("SD_LIST:");
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/upload_audio", HTTP_POST, []() {
    Serial2.println("SD_LIST:" + getAudioFileList());
    server.sendHeader("Location", "/");
    server.send(303);
  }, []() {
    if (!sdReady) return;
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      String fn = upload.filename;
      int slash = fn.lastIndexOf('/');
      if (slash >= 0) fn = fn.substring(slash + 1);
      uploadFile = SD_MMC.open("/audio/" + fn, FILE_WRITE);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      if (uploadFile) uploadFile.write(upload.buf, upload.currentSize);
    } else if (upload.status == UPLOAD_FILE_END) {
      if (uploadFile) uploadFile.close();
    }
  });

  server.on("/update", HTTP_POST, []() {
    server.send(200, "text/plain", Update.hasError() ? "FAILED" : "SUCCESS! Rebooting...");
    delay(1000);
    ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (upload.status == UPLOAD_FILE_WRITE) Update.write(upload.buf, upload.currentSize);
    else if (upload.status == UPLOAD_FILE_END) Update.end(true);
  });

  server.begin();
}

void setup() {
  Serial2.begin(115200, SERIAL_8N1, CAM_UART_RX, CAM_UART_TX);
  initSDCard();
  initCamera();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(400);

  MDNS.begin("datuliya02-cam");
  setupWebRoutes();
  Serial2.println("SD_LIST:" + getAudioFileList());
}

void loop() {
  server.handleClient();
  if (Serial2.available()) {
    String cmd = Serial2.readStringUntil('\n');
    cmd.trim();
    if (cmd.startsWith(CMD_MEM_SAVE) && sdReady) {
      File f = SD_MMC.open("/memory/profile.txt", FILE_APPEND);
      if (f) { f.println(cmd.substring(strlen(CMD_MEM_SAVE))); f.close(); }
    } else if (cmd == "CAM:GET_LIST") {
      Serial2.println("SD_LIST:" + getAudioFileList());
    } else if (cmd.startsWith("CAM:PLAY:")) {
      streamWavToS3(cmd.substring(9));
    } else if (cmd == "CAM:VISION_AI") {
      captureAndSendVisionToS3();
    }
  }
}
