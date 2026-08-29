#pragma once

// ================================================================
//  Noby — Global configuration, pins, constants
// ================================================================

#include <Arduino.h>

// ---- Display ----
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64

// ---- Pins ----
#define STATUS_LED_PIN  2
#define PINK_LED_PIN    12
#define BUZZER_PIN      13

// Touch plates (D15, D33, D32, D4)
#define TOUCH_COUNT  4

// Motor driver (TB6612 / similar dual H-bridge)
#define PWMA  25
#define AIN1  26
#define AIN2  27
#define PWMB  14
#define BIN1  18
#define BIN2  19

// ---- Wi-Fi AP (string literals via #define avoid multiple-definition) ----
#define WIFI_SSID      "Noby"
#define WIFI_PASSWORD  "12345678"

// ---- Timing ----
#define TOUCH_DEBOUNCE_MS         50UL
#define SCREENSAVER_TIMEOUT_MS    (6UL * 60UL * 1000UL)  // 6 min
#define D4_WIGGLE_GRACE_MS        400UL
#define D4_HOLD_CALM_MS           3000UL
#define D4_WIGGLE_SPEED           50

// ---- Learner / Memory (upgraded) ----
// Event ring buffer: 256 events ≈ 2.5 KB RAM — plenty of history for export
#define EVENT_LOG_SIZE            256
#define MEMORY_SAVE_INTERVAL_MS   (60UL * 1000UL)

// Network: 16 → 16 → 6  (still only ~1.5 KB of int8 weights)
#define LEARNER_INPUT_DIM         16
#define LEARNER_HIDDEN_DIM        16
#define LEARNER_OUTPUT_DIM        6
#define WEIGHT_SCALE              64

// ---- Face text messages ----
// Lower cooldown so the face "speaks" more often; text is large enough to read from ~50 cm
#define FACE_TEXT_COOLDOWN_MS     9000UL

// Touch pin array — defined once in touch.cpp
extern const uint8_t TOUCH_PINS[TOUCH_COUNT];
