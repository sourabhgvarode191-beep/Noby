#pragma once

// ============================================================================
//  NobyOS 3.2 — Global Hardware Pinout & System Configuration
//  Target: ESP32-D0WD-V3 (ESP32 Dev Module, min_spiffs partition)
// ============================================================================

#include <Arduino.h>

#if __has_include("local_secrets.h")
  #include "local_secrets.h"
#endif

#ifndef DEFAULT_WIFI_SSID
  #define DEFAULT_WIFI_SSID ""
#endif
#ifndef DEFAULT_WIFI_PASS
  #define DEFAULT_WIFI_PASS ""
#endif

#define NOBY_FW_NAME         "NobyOS"
#define NOBY_FW_VERSION      "3.4.0"

// ---- Display (SSD1306 128x64 I2C) ----
#define SCREEN_WIDTH         128
#define SCREEN_HEIGHT        64
#define OLED_I2C_ADDR        0x3C
#define I2C_SDA_PIN          21
#define I2C_SCL_PIN          22
#define I2C_FAST_CLOCK_HZ    400000UL
#define DEFAULT_OLED_CONTRAST 184

// ---- LEDs & Audio ----
// Note: GPIO 12 is MTDI boot strapping pin; initialized strictly post-boot.
#define STATUS_LED_PIN       2
#define PINK_LED_PIN         12
#define BUZZER_PIN           13

// ---- Verified Touch Plates (touch_pins.txt; L<->R actions flipped in robot_types.cpp) ----
#define TOUCH_COUNT          4
#define TOUCH_PIN_CHEEK      33   // T8 (physical Cheek -> Cheek action)
#define TOUCH_PIN_HEAD       4    // T0 (physical Head  -> Head action)
#define TOUCH_PIN_RIGHT      32   // T9 (physical Right -> Left action)
#define TOUCH_PIN_LEFT       15   // T3 (physical Left  -> Right action)

enum PlateIdx : uint8_t {
  PL_CHEEK = 0,
  PL_HEAD  = 1,
  PL_RIGHT = 2,
  PL_LEFT  = 3
};

// ---- Motor Driver (TB6612 / Dual H-Bridge — Tank-Drive N20 Gear Motors) ----
#define PWMA_PIN             25
#define AIN1_PIN             26
#define AIN2_PIN             27
#define PWMB_PIN             14
#define BIN1_PIN             18
#define BIN2_PIN             19

// ---- Default Network & Diagnostics ----
#define DEFAULT_ROBOT_NAME   "Noby"
#define DEFAULT_AP_SSID      "Noby-Setup"
#define DEFAULT_AP_PASS      "12345678"
#define MDNS_HOSTNAME        "noby"
#define WS_PORT              81
#define MAX_WS_CLIENTS       4
#define MAX_WIFI_PROFILES    16
#define DIAG_HIST_CAP        24
#define DEFAULT_PING_TARGET  "192.168.31.1"
#define DEFAULT_PING_INT_SEC 5
#define DEFAULT_SPEED_URL    "http://speed.cloudflare.com/__down?bytes=262144"

// ---- Clock & Alarms ----
#define DEFAULT_NTP_SERVER   "pool.ntp.org"
#define DEFAULT_NTP_FALLBACK "time.google.com"
#define DEFAULT_TZ_OFFSET_S  19800L  // IST +05:30
#define MAX_ALARMS           4
#define WAKE_CLOCK_SPLASH_MS 5000UL

// ---- Power & CPU Frequency ----
#define DEFAULT_SLEEP_SEC    0       // NEVER sleep by default (only manual sleep / alarm wake)
#define DEFAULT_ROAM_MIN     1       // Autonomous check-in interval (minutes)
#define DEFAULT_ROAM_MAX_DAY 24      // Max autonomous tank wiggles per day
#define CPU_ACTIVE_MHZ       240     // Steady 240 MHz while Wi-Fi/UI runs (zero PLL drops)
#define CPU_SLEEP_MHZ        80      // Drops to 80 MHz when shutting down Wi-Fi for deep sleep
#define OLED_DIM_LEAD_MS     8000UL

// ---- RTOS Task Timing ----
#define CTRL_TICK_MS         10UL
#define OLED_TICK_MS         40UL
#define TELEMETRY_TICK_MS    120UL

// ---- Safety & Motor Physics ----
#define JOYSTICK_DEADMAN_MS  700UL   // Smooth jitter tolerance, safe auto-stop <1s
#define MOTOR_SLEW_STEP      10
#define MOTOR_REV_DEAD_MS    40UL
#define MOTOR_KICK_MS        22UL

// ---- Touch DSP Timing ----
#define TOUCH_TAP_MAX_MS     380UL
#define TOUCH_MULTITAP_MS    340UL
#define TOUCH_BACK_HOLD_MS   800UL
#define TOUCH_CHORD_2S_MS    2000UL
#define TOUCH_CHORD_5S_MS    5000UL
#define TOUCH_DEFAULT_SENS   84

// ---- Storage (LittleFS) ----
#define PATH_CONFIG_JSON     "/config.json"
#define PATH_WIFI_JSON       "/wifi.json"
#define PATH_ALARMS_JSON     "/alarms.json"
#define PATH_CLOCK_JSON      "/clock.json"
#define MAX_LAP_HISTORY      64

extern const uint8_t TOUCH_PINS[TOUCH_COUNT];
