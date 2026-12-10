#pragma once

// ============================================================================
//  NobyOS 2.0 — Global Hardware Pinout & System Configuration
//  Target: ESP32 Dev Module (immutable hardware)
// ============================================================================

#include <Arduino.h>

#define NOBY_FW_NAME         "NobyOS"
#define NOBY_FW_VERSION      "2.0.0"

// ---- Display (SSD1306 128x64 I2C) ----
#define SCREEN_WIDTH         128
#define SCREEN_HEIGHT        64
#define OLED_I2C_ADDR        0x3C
#define I2C_SDA_PIN          21
#define I2C_SCL_PIN          22
#define I2C_FAST_CLOCK_HZ    400000UL

// ---- LEDs & Audio ----
// Note: GPIO 12 is MTDI boot strapping pin; initialized strictly post-boot.
#define STATUS_LED_PIN       2
#define PINK_LED_PIN         12
#define BUZZER_PIN           13

// ---- Capacitive Touch Plates ----
#define TOUCH_COUNT          4
#define TOUCH_PIN_0          15   // Top / Front-Happy / Menu Select
#define TOUCH_PIN_1          33   // Left Flank / Menu Up
#define TOUCH_PIN_2          32   // Right Flank / Menu Down
#define TOUCH_PIN_3          4    // Back / Wiggle / Menu Back

// ---- Motor Driver (TB6612 / Dual H-Bridge) ----
#define PWMA_PIN             25
#define AIN1_PIN             26
#define AIN2_PIN             27
#define PWMB_PIN             14
#define BIN1_PIN             18
#define BIN2_PIN             19

// ---- Default Network ----
#define DEFAULT_ROBOT_NAME   "Noby"
#define DEFAULT_AP_SSID      "Noby"
#define DEFAULT_AP_PASS      "12345678"
#define MDNS_HOSTNAME        "noby"
#define WS_PORT              81
#define MAX_WS_CLIENTS       4

// ---- RTOS Task Timing & Cadence ----
#define CTRL_TICK_MS         10UL    // 100 Hz Touch DSP, Motor Slew, Audio Synth, LEDs
#define BRAIN_TICK_MS        50UL    // 20 Hz Homeostasis, Modes, Contextual RL
#define OLED_TICK_MS         35UL    // ~28 FPS OLED rendering
#define TELEMETRY_TICK_MS    75UL    // ~13 Hz WebSocket live telemetry

// ---- Safety & Motor Physics ----
#define JOYSTICK_DEADMAN_MS  380UL   // Auto-stop if drive stream drops
#define MOTOR_SLEW_STEP      9       // Max PWM/pct step per 10ms tick
#define MOTOR_REV_DEAD_MS    40UL    // Zero-crossing coast before polarity flip
#define MOTOR_KICK_MS        25UL    // Anti-stiction kick pulse from rest

// ---- Touch DSP Timing ----
#define TOUCH_TAP_MAX_MS     380UL
#define TOUCH_MULTITAP_MS    340UL
#define TOUCH_LONG_HOLD_MS   1100UL
#define TOUCH_DEEP_HOLD_MS   2800UL
#define TOUCH_SWIPE_WIN_MS   460UL

// ---- Storage (LittleFS) ----
#define PATH_CONFIG_JSON     "/config.json"
#define PATH_BRAIN_BIN       "/brain.bin"
#define PATH_JOURNAL_LOG     "/journal.jsonl"
#define DIR_MACROS           "/macros"
#define MAX_JOURNAL_BYTES    24576UL
#define MAX_MACRO_STEPS      16
#define MAX_MACRO_LIST       16
#define BRAIN_AUTOSAVE_MS    45000UL

// ---- Optional Safe I2C Probe ----
#define MPU6050_I2C_ADDR     0x68

// ---- Groq Cloud AI (active when Wi-Fi STA is connected) ----
#define GROQ_API_URL         "https://api.groq.com/openai/v1/chat/completions"
#define DEFAULT_GROQ_MODEL   "qwen/qwen3.8-27b"
#define DEFAULT_GROQ_KEY     ""  // Enter key in Web Cockpit Setup tab (persisted in LittleFS /config.json)
#define GROQ_THOUGHT_MS      75000UL

extern const uint8_t TOUCH_PINS[TOUCH_COUNT];
