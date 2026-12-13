#pragma once
#include <Arduino.h>

// =========================================================
// 1. ESP32-S3 N16R8 LOCKED SAFE PINS (16MB Flash / 8MB PSRAM)
// =========================================================
#define S3_TFT_CS         10
#define S3_TFT_DC          9
#define S3_TFT_RST         8
#define S3_TFT_MOSI       11
#define S3_TFT_SCLK       12

#define S3_MIC_PIN         4
#define S3_I2S_BCLK       15
#define S3_I2S_LRC        16
#define S3_I2S_DIN         7

#define S3_MATRIX_PIN     14   // 7x7 Front Matrix (49 LEDs, Full Brightness)
#define S3_MATRIX_COUNT   49

#define S3_TOUCH_HEAD      5   // Plastic Head Foil + Cello Tape (No Resistor)
#define S3_TOUCH_BODY      6   // Wood Chassis Foil + Screw + Tape (No Resistor)
#define S3_DHT_PIN        13
#define S3_BACKUP_LED     38
#define S3_NECK_SERVO     40
#define S3_I2C_SDA        21
#define S3_I2C_SCL        47

// Dual Stepper Motors (Arms)
#define S3_STEP1_P1        1
#define S3_STEP1_P2        2
#define S3_STEP1_P3       42
#define S3_STEP1_P4       41

#define S3_STEP2_P1       39
#define S3_STEP2_P2       48
#define S3_STEP2_P3       19
#define S3_STEP2_P4       20

// Inter-Board UARTs on ESP32-S3
#define S3_NODE_TX        43   // To NodeMCU RX (D5) @ 9600
#define S3_NODE_RX        44   // To NodeMCU TX (D6) @ 9600
#define S3_CAM_TX         17   // To ESP32-CAM RX (12) @ 115200
#define S3_CAM_RX         18   // To ESP32-CAM TX (13) @ 115200

// =========================================================
// 2. NODEMCU (ESP8266) LOCKED SAFE PINS
// =========================================================
#define NODE_LED_PIN      D4   // GPIO 2 (30 Chassis LEDs in White Diffuser)
#define NODE_LED_COUNT    30   // FL:8, ML:4, BL:3, BR:3, MR:4, FR:8

#define NODE_MOTOR_IN1    D1   // GPIO 5
#define NODE_MOTOR_IN2    D2   // GPIO 4
#define NODE_MOTOR_IN3    D3   // GPIO 0
#define NODE_MOTOR_IN4    D7   // GPIO 13

#define NODE_US_F_TRIG    D0   // GPIO 16
#define NODE_US_F_ECHO    D8   // GPIO 15
#define NODE_US_B_TRIG     3   // RX (GPIO 3)
#define NODE_US_B_ECHO    A0   // Analog Read

#define NODE_UART_RX      D5   // GPIO 14 (From S3 TX 43)
#define NODE_UART_TX      D6   // GPIO 12 (To S3 RX 44)

// =========================================================
// 3. ESP32-CAM (4MB PSRAM) LOCKED SAFE PINS
// =========================================================
#define CAM_UART_TX       13   // To S3 RX 18
#define CAM_UART_RX       12   // To S3 TX 17

// =========================================================
// 4. INTER-BOARD UART COMMANDS
// =========================================================
// Movement Commands (S3 -> NodeMCU)
#define CMD_MOVE_FWD      "MV:FWD"
#define CMD_MOVE_BACK     "MV:BACK"
#define CMD_MOVE_LEFT     "MV:LEFT"
#define CMD_MOVE_RIGHT    "MV:RIGHT"
#define CMD_MOVE_STOP     "MV:STOP"

// 30-LED Chassis & VU Meter Commands (S3/CAM -> NodeMCU)
#define CMD_VU_LEVEL      "VU:"       // VU:0 to VU:4 (Mid VU bars)
#define CMD_VU_THEME      "VT:"       // VT:0 (Rainbow), VT:1 (BluePink), VT:2 (Fire)
#define CMD_LED_NIGHT     "LD:NIGHT"  // Baby Night-Lamp Mode
#define CMD_LED_NORMAL    "LD:NORM"   // Normal Headlight + VU Mode
#define CMD_LED_SLEEP     "LD:SLEEP"  // All LEDs & Motors Off

// Vision, Audio & Self-Learning Commands (S3 <-> ESP32-CAM)
#define CMD_CAM_SNAP      "CM:SNAP"   // Click & Save Photo to /photos
#define CMD_MEM_GET       "MM:GET"    // Read Learned Profile
#define CMD_MEM_SAVE      "MM:ADD:"   // Save New Fact to /memory/profile.txt
#define CMD_AUDIO_PLAY    "SD:PLAY:"  // Play Song/Bhajan/Animal Sound from SD
#define CMD_AUDIO_STOP    "SD:STOP"   // Stop SD Audio
