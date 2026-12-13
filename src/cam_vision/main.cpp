#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include "FS.h"
#include "SD_MMC.h"
#include "SerialProtocol.h"

const char* WIFI_SSID     = "realme narzo 60 X";
const char* WIFI_PASSWORD = "987654321";

WebServer server(80);
File uploadFile;

void initFolders() {
  if (!SD_MMC.exists("/photos")) SD_MMC.mkdir("/photos");
  if (!SD_MMC.exists("/memory")) SD_MMC.mkdir("/memory");
  if (!SD_MMC.exists("/audio"))  SD_MMC.mkdir("/audio");
}

void appendMemoryLog(String note) {
  File f = SD_MMC.open("/memory/profile.txt", FILE_APPEND);
  if (f) { f.println(note); f.close(); }
}

String buildDashboardHTML() {
  String html = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>Datuliya Baby 02</title><style>body{font-family:sans-serif;background:#111;color:#fff;padding:15px;}";
  html += ".card{background:#1e1e1e;padding:15px;border-radius:10px;margin-bottom:15px;}";
  html += "a.btn,button,input[type=submit]{display:inline-block;background:#00c853;color:#fff;text-decoration:none;border:none;padding:8px 14px;border-radius:6px;font-weight:bold;margin:4px 2px;}";
  html += ".del{background:#d50000;padding:4px 8px;font-size:12px;}</style></head><body>";
  html += "<h2>Datuliya Baby 02 Dashboard</h2>";

  // 1. Display & VU Meter Controls
  html += "<div class='card'><h3>1. Chassis VU & Display Settings</h3>";
  html += "<a class='btn' href='/cmd?c=VT:0'>Rainbow VU</a>";
  html += "<a class='btn' href='/cmd?c=VT:1'>Blue-Pink VU</a>";
  html += "<a class='btn' href='/cmd?c=VT:2'>Fire VU</a>";
  html += "<a class='btn' href='/cmd?c=LD:NIGHT'>Night Lamp</a>";
  html += "<a class='btn' href='/cmd?c=LD:NORM'>Normal Mode</a></div>";

  // 2. Upload Songs / Bhajan / Animal Sounds
  html += "<div class='card'><h3>2. Upload Song / Bhajan / Animal Sound</h3>";
  html += "<form method='POST' action='/upload_audio' enctype='multipart/form-data'>";
  html += "<input type='file' name='audio' accept='.wav,.mp3' required><br><br>";
  html += "<input type='submit' value='Upload to SD Card'></form></div>";

  // 3. SD Files List & Delete
  html += "<div class='card'><h3>3. SD Card Files</h3><ul>";
  const char* dirs[] = {"/audio", "/photos"};
  for (int d = 0; d < 2; d++) {
    File root = SD_MMC.open(dirs[d]);
    File file = root.openNextFile();
    while (file) {
      String fname = String(dirs[d]) + "/" + String(file.name());
      html += "<li>" + fname + " <a class='btn del' href='/delete?file=" + fname + "'>Delete</a></li>";
      file = root.openNextFile();
    }
  }
  html += "</ul></div>";

  // 4. Learned Memory
  html += "<div class='card'><h3>4. Learned Memory</h3><pre>";
  File mem = SD_MMC.open("/memory/profile.txt");
  if (mem) { while (mem.available()) html += (char)mem.read(); mem.close(); }
  html += "</pre></div>";

  // 5. Web OTA Update
  html += "<div class='card'><h3>5. Wireless Firmware Update (OTA)</h3>";
  html += "<form method='POST' action='/update' enctype='multipart/form-data'>";
  html += "<input type='file' name='firmware' accept='.bin' required><br><br>";
  html += "<input type='submit' value='Update ESP32-CAM'></form></div>";

  html += "</body></html>";
  return html;
}

void setupWebRoutes() {
  server.on("/", HTTP_GET, []() { server.send(200, "text/html", buildDashboardHTML()); });

  server.on("/cmd", HTTP_GET, []() {
    if (server.hasArg("c")) Serial2.println(server.arg("c"));
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/delete", HTTP_GET, []() {
    if (server.hasArg("file")) {
      String path = server.arg("file");
      if (SD_MMC.exists(path)) SD_MMC.remove(path);
    }
    server.sendHeader("Location", "/");
    server.send(303);
  });

  server.on("/upload_audio", HTTP_POST, []() {
    server.sendHeader("Location", "/");
    server.send(303);
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      uploadFile = SD_MMC.open("/audio/" + upload.filename, FILE_WRITE);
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
  if (SD_MMC.begin("/sdcard", true)) initFolders();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(400);

  MDNS.begin("datuliya02"); // Mobile browser me http://datuliya02.local khulega
  setupWebRoutes();
}

void loop() {
  server.handleClient();
  if (Serial2.available()) {
    String cmd = Serial2.readStringUntil('\n');
    cmd.trim();
    if (cmd.startsWith(CMD_MEM_SAVE)) appendMemoryLog(cmd.substring(strlen(CMD_MEM_SAVE)));
  }
}
