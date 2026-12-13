#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <Adafruit_NeoPixel.h>
#include <SoftwareSerial.h>
#include "SerialProtocol.h"

const char* WIFI_SSID     = "realme narzo 60 X";
const char* WIFI_PASSWORD = "987654321";

Adafruit_NeoPixel leds(NODE_LED_COUNT, NODE_LED_PIN, NEO_GRB + NEO_KHZ800);
SoftwareSerial s3Serial(NODE_UART_RX, NODE_UART_TX);

String currentMove = "STOP";
int vuLevel        = 0;     // 0 to 4
int vuTheme        = 0;     // 0=Rainbow, 1=Blue-Pink, 2=Fire
bool nightMode     = false;
uint16_t hueOffset = 0;
unsigned long lastAnimMs = 0;
int alertPattern   = 0;

void stopMotors() {
  digitalWrite(NODE_MOTOR_IN1, LOW);
  digitalWrite(NODE_MOTOR_IN2, LOW);
  digitalWrite(NODE_MOTOR_IN3, LOW);
  digitalWrite(NODE_MOTOR_IN4, LOW);
  currentMove = "STOP";
}

void moveForward() {
  digitalWrite(NODE_MOTOR_IN1, HIGH); digitalWrite(NODE_MOTOR_IN2, LOW);
  digitalWrite(NODE_MOTOR_IN3, HIGH); digitalWrite(NODE_MOTOR_IN4, LOW);
  currentMove = "FWD";
}

void moveBackward() {
  digitalWrite(NODE_MOTOR_IN1, LOW); digitalWrite(NODE_MOTOR_IN2, HIGH);
  digitalWrite(NODE_MOTOR_IN3, LOW); digitalWrite(NODE_MOTOR_IN4, HIGH);
  currentMove = "BACK";
}

void turnLeft() {
  digitalWrite(NODE_MOTOR_IN1, LOW); digitalWrite(NODE_MOTOR_IN2, HIGH);
  digitalWrite(NODE_MOTOR_IN3, HIGH); digitalWrite(NODE_MOTOR_IN4, LOW);
  currentMove = "LEFT";
}

void turnRight() {
  digitalWrite(NODE_MOTOR_IN1, HIGH); digitalWrite(NODE_MOTOR_IN2, LOW);
  digitalWrite(NODE_MOTOR_IN3, LOW); digitalWrite(NODE_MOTOR_IN4, HIGH);
  currentMove = "RIGHT";
}

long getFrontDistanceCm() {
  digitalWrite(NODE_US_F_TRIG, LOW); delayMicroseconds(2);
  digitalWrite(NODE_US_F_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(NODE_US_F_TRIG, LOW);
  long dur = pulseIn(NODE_US_F_ECHO, HIGH, 15000);
  return (dur == 0) ? 999 : (dur * 0.034 / 2);
}

bool isBackBlocked() {
  digitalWrite(NODE_US_B_TRIG, LOW); delayMicroseconds(2);
  digitalWrite(NODE_US_B_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(NODE_US_B_TRIG, LOW);
  delay(5);
  return (analogRead(NODE_US_B_ECHO) > 650);
}

uint32_t getVuColor(int step, int total) {
  if (vuTheme == 1) {
    // Cyber Blue-Pink
    return (step % 2 == 0) ? leds.Color(0, 180, 255) : leds.Color(255, 20, 147);
  } else if (vuTheme == 2) {
    // Fire Theme
    return leds.Color(255, step * 50, 0);
  }
  // Changeable Rainbow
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
  if (frontDist < 35) {
    // Ultrasonic detect -> Blue & Pink alag-alag patterns
    alertPattern = (millis() / 2000) % 3;
    for (int i = 0; i < 8; i++) {
      uint32_t cLeft, cRight;
      if (alertPattern == 0) {
        cLeft  = blinkState ? leds.Color(0, 120, 255) : leds.Color(255, 20, 147);
        cRight = blinkState ? leds.Color(255, 20, 147) : leds.Color(0, 120, 255);
      } else if (alertPattern == 1) {
        cLeft = cRight = ((i + (millis() / 150)) % 2 == 0) ? leds.Color(0, 150, 255) : leds.Color(255, 0, 128);
      } else {
        cLeft = leds.Color(0, 150, 255);
        cRight = leds.Color(255, 20, 147);
      }
      leds.setPixelColor(i, cLeft);
      leds.setPixelColor(22 + i, cRight);
    }
  } else {
    // Normal White Headlights
    uint32_t headCol = (currentMove == "FWD") ? leds.Color(255, 255, 255) : leds.Color(140, 160, 200);
    for (int i = 0; i < 8; i++) {
      leds.setPixelColor(i, headCol);
      leds.setPixelColor(22 + i, headCol);
    }
  }

  // 2. MID VU METER + CHANGEABLE RAINBOW: Left (8..11) & Right (18..21)
  int activeBars = (vuLevel > 0) ? vuLevel : 4; // Voice par VU bar, silent par full rainbow
  for (int b = 0; b < 4; b++) {
    uint32_t c = (b < activeBars) ? getVuColor(b, 4) : leds.Color(0, 0, 0);
    leds.setPixelColor(8 + b, c);       // Mid Left (front to back)
    leds.setPixelColor(21 - b, c);      // Mid Right (front to back symmetric)
  }

  // 3. BACK INDICATORS: Back Left (12..14) & Back Right (15..17)
  uint32_t backL = leds.Color(40, 0, 0);
  uint32_t backR = leds.Color(40, 0, 0);
  if (currentMove == "LEFT") {
    backL = blinkState ? leds.Color(255, 110, 0) : leds.Color(0, 0, 0);
  } else if (currentMove == "RIGHT") {
    backR = blinkState ? leds.Color(255, 110, 0) : leds.Color(0, 0, 0);
  } else if (currentMove == "STOP") {
    backL = backR = leds.Color(255, 0, 0); // Bright Red Brake Light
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
  pinMode(NODE_MOTOR_IN1, OUTPUT); pinMode(NODE_MOTOR_IN2, OUTPUT);
  pinMode(NODE_MOTOR_IN3, OUTPUT); pinMode(NODE_MOTOR_IN4, OUTPUT);
  stopMotors();

  pinMode(NODE_US_F_TRIG, OUTPUT); pinMode(NODE_US_F_ECHO, INPUT);
  pinMode(NODE_US_B_TRIG, OUTPUT);

  leds.begin();
  leds.setBrightness(255); // Full brightness inside white plastic diffuser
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

  if (currentMove == "FWD" && fDist < 25) stopMotors();
  if (currentMove == "BACK" && isBackBlocked()) stopMotors();

  if (s3Serial.available()) {
    String cmd = s3Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == CMD_MOVE_FWD && fDist >= 25) moveForward();
    else if (cmd == CMD_MOVE_BACK && !isBackBlocked()) moveBackward();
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
