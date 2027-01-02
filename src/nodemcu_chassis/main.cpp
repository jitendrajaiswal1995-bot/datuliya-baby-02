#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <Adafruit_NeoPixel.h>
#include <SoftwareSerial.h>
#include "SerialProtocol.h"

const char* WIFI_SSID     = "realme narzo 60 X";
const char* WIFI_PASSWORD = "087654821";

// Final Tested Hardware Pins (Matches your soldered & tested chassis)
#define M_IN1 D1 // GPIO 5 (Left Motor)
#define M_IN2 D2 // GPIO 4 (Left Motor)
#define M_IN3 D5 // GPIO 14 (Right Motor)
#define M_IN4 D6 // GPIO 12 (Right Motor)

#define US_F_TRIG D8 // GPIO 15 (Front TRIG)
#define US_F_ECHO D7 // GPIO 13 (Front ECHO with soldered 1k resistor)

#define S3_RX_PIN D3 // GPIO 0 (Connect to ESP32-S3 TX GPIO 43)
#define S3_TX_PIN D0 // GPIO 16 (Connect to ESP32-S3 RX GPIO 44)

Adafruit_NeoPixel leds(NODE_LED_COUNT, NODE_LED_PIN, NEO_GRB + NEO_KHZ800);
SoftwareSerial s3Serial(S3_RX_PIN, S3_TX_PIN);

String currentMove = "STOP";
int vuLevel        = 0;     // 0 to 4
int vuTheme        = 0;     // 0=Rainbow, 1=Blue-Pink, 2=Fire
bool nightMode     = false;
uint16_t hueOffset = 0;
unsigned long lastAnimMs = 0;
int alertPattern   = 0;

void stopMotors() {
  digitalWrite(M_IN1, LOW);
  digitalWrite(M_IN2, LOW);
  digitalWrite(M_IN3, LOW);
  digitalWrite(M_IN4, LOW);
  currentMove = "STOP";
}

void moveForward() {
  digitalWrite(M_IN1, HIGH); digitalWrite(M_IN2, LOW);
  digitalWrite(M_IN3, HIGH); digitalWrite(M_IN4, LOW);
  currentMove = "FWD";
}

void moveBackward() {
  digitalWrite(M_IN1, LOW); digitalWrite(M_IN2, HIGH);
  digitalWrite(M_IN3, LOW); digitalWrite(M_IN4, HIGH);
  currentMove = "BACK";
}

void turnLeft() {
  digitalWrite(M_IN1, LOW);  digitalWrite(M_IN2, HIGH);
  digitalWrite(M_IN3, HIGH); digitalWrite(M_IN4, LOW);
  currentMove = "LEFT";
}

void turnRight() {
  digitalWrite(M_IN1, HIGH); digitalWrite(M_IN2, LOW);
  digitalWrite(M_IN3, LOW);  digitalWrite(M_IN4, HIGH);
  currentMove = "RIGHT";
}

long getFrontDistanceCm() {
  digitalWrite(US_F_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(US_F_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(US_F_TRIG, LOW);
  long dur = pulseIn(US_F_ECHO, HIGH, 20000);
  return (dur == 0) ? 999 : (dur * 0.034 / 2);
}

// Back Ultrasonic is now handled directly by ESP32-S3 (GPIO 38, 3)
bool isBackBlocked() {
  return false;
}

uint32_t getVuColor(int step, int total) {
  if (vuTheme == 1) {
    return (step % 2 == 0) ? leds.Color(0, 180, 255) : leds.Color(255, 20, 147);
  } else if (vuTheme == 2) {
    return leds.Color(255, step * 50, 0);
  }
  uint16_t h = hueOffset + (step * 65536L / total);
  return leds.gamma32(leds.ColorHSV(h));
}

void renderChassisLeds(long frontDist) {
  if (millis() - lastAnimMs < 40) return;
  lastAnimMs = millis();
  hueOffset += 512;
  bool blinkState = ((millis() / 250) % 2 == 0);

  if (nightMode) {
    for (int i = 0; i < NODE_LED_COUNT; i++) leds.setPixelColor(i, leds.Color(60, 30, 5));
    leds.show();
    return;
  }

  // 1. FRONT HEADLIGHTS: Left (0..7) & Right (22..29)
  if (frontDist < 25) {
    alertPattern = (millis() / 2000) % 3;
    for (int i = 0; i < 8; i++) {
      uint32_t cLeft, cRight;
      if (alertPattern == 0) {
        cLeft  = blinkState ? leds.Color(0, 120, 255) : leds.Color(255, 20, 147);
        cRight = blinkState ? leds.Color(255, 20, 147) : leds.Color(0, 120, 255);
      } else if (alertPattern == 1) {
        cLeft = cRight = (((millis() / 150) % 2 == 0) ? leds.Color(0, 150, 255) : leds.Color(255, 0, 128));
      } else {
        cLeft  = leds.Color(0, 150, 255);
        cRight = leds.Color(255, 20, 147);
      }
      leds.setPixelColor(i, cLeft);
      leds.setPixelColor(22 + i, cRight);
    }
  } else {
    uint32_t headCol = (currentMove == "FWD") ? leds.Color(255, 255, 255) : leds.Color(140, 160, 200);
    for (int i = 0; i < 8; i++) {
      leds.setPixelColor(i, headCol);
      leds.setPixelColor(22 + i, headCol);
    }
  }

  // 2. MID VU METER + CHANGEABLE RAINBOW: Left (8..11) & Right (18..21)
  int activeBars = (vuLevel > 0) ? vuLevel : 4;
  for (int b = 0; b < 4; b++) {
    uint32_t c = (b < activeBars) ? getVuColor(b, 4) : leds.Color(0, 0, 0);
    leds.setPixelColor(8 + b, c);
    leds.setPixelColor(21 - b, c);
  }

  // 3. BACK INDICATORS: Back Left (12..14) & Back Right (15..17)
  uint32_t backL = leds.Color(40, 0, 0);
  uint32_t backR = leds.Color(40, 0, 0);
  if (currentMove == "LEFT") {
    backL = blinkState ? leds.Color(255, 110, 0) : leds.Color(0, 0, 0);
  } else if (currentMove == "RIGHT") {
    backR = blinkState ? leds.Color(255, 110, 0) : leds.Color(0, 0, 0);
  } else if (currentMove == "STOP") {
    backL = backR = leds.Color(255, 0, 0);
  } else if (currentMove == "BACK") {
    backL = backR = blinkState ? leds.Color(255, 255, 255) : leds.Color(255, 0, 0);
  }
  for (int i = 0; i < 3; i++) {
    leds.setPixelColor(12 + i, backL);
    leds.setPixelColor(15 + i, backR);
  }

  leds.show();
}

void setup() {
  pinMode(M_IN1, OUTPUT); pinMode(M_IN2, OUTPUT);
  pinMode(M_IN3, OUTPUT); pinMode(M_IN4, OUTPUT);
  stopMotors();

  pinMode(US_F_TRIG, OUTPUT); pinMode(US_F_ECHO, INPUT);

  leds.begin();
  leds.setBrightness(220);
  leds.show();

  s3Serial.begin(9600);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ArduinoOTA.setHostname("datuliya02-nodemcu");
  ArduinoOTA.begin();
}

void loop() {
  ArduinoOTA.handle();
  long fDist = getFrontDistanceCm();

  if (currentMove == "FWD" && fDist < 20) stopMotors();

  if (s3Serial.available()) {
    String cmd = s3Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == CMD_MOVE_FWD && fDist >= 20) moveForward();
    else if (cmd == CMD_MOVE_BACK) moveBackward();
    else if (cmd == CMD_MOVE_LEFT) turnLeft();
    else if (cmd == CMD_MOVE_RIGHT) turnRight();
    else if (cmd == CMD_MOVE_STOP) stopMotors();
    else if (cmd.startsWith(CMD_VU_LEVEL)) vuLevel = cmd.substring(3).toInt();
    else if (cmd.startsWith(CMD_VU_THEME)) vuTheme = cmd.substring(3).toInt();
    else if (cmd == CMD_LED_NIGHT) nightMode = true;
    else if (cmd == CMD_LED_NORMAL) nightMode = false;
  }

  renderChassisLeds(fDist);
}
