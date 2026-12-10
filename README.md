# NobyOS 2.0 — Ground-Up Firmware Redesign

Complete ground-up software redesign for the **Noby ESP32 Robot**, preserving 100% of the original hardware while upgrading concurrency, capacitive touch gestures, motor physics, OLED small-text UI, audio synthesis, contextual reinforcement learning, multi-mode autonomy, LittleFS storage, and a live WebSocket cockpit.

## Architecture Overview

- **Core 1 (Real-Time Robot Engine)**:
  - **100 Hz Control Tick**: Median-filtered adaptive capacitive Touch DSP (`touch_dsp`), slew-limited motor physics & keyframe choreographer (`motion_engine`), non-blocking pitch-glide/RTTTL audio synth + LEDC PWM lighting (`audio_led`).
  - **20 Hz Cognitive Tick**: 8-axis emotional homeostasis, all 16 reachable moods, Softmax Contextual Bandit RL (`brain_ai`), and 5 operating modes (`Companion`, `Explorer`, `Sentry`, `Touch Rhythm Game`, `Macro`).
  - **~28 FPS 400 kHz I2C OLED Renderer (`oled_ui`)**: Smoothly interpolated vector eyes, toggleable small-text Micro-HUD, non-destructive bottom speech bubbles & multi-line text cards, contrast-dimming burn-in protection, and 5 interactive pages.
- **Core 0 (Network, Persistence & Shell)**:
  - **Wi-Fi AP + STA** (`Noby` / `12345678` + optional home Wi-Fi), Captive Portal DNS, mDNS (`http://noby.local`), HTTP REST API, Web OTA updates, and zero-dependency RFC 6455 **WebSocket server** (`:81`) driving a live Mini-OLED mirror cockpit (`net_cockpit` + `web_assets.h`).
  - **LittleFS Persistence (`memory_fs`)**: `/config.json`, checksummed `/brain.bin`, up to 16 choreography macros in `/macros/*.json`, and rotating `/journal.jsonl`.
  - **Groq Cloud AI (`groq_ai`)**: Asynchronous TLS client on Core 0 using `qwen/qwen3.8-27b` whenever Wi-Fi STA is connected — powers embodied chat (`ask`), autonomous inner reflections, and natural-language choreography generation (`aimacro`). Set your home Wi-Fi and Groq API key in the Web Cockpit **Setup** tab (saved to LittleFS `/config.json`) or via Serial `wifi <ssid> <pass>` to go online.
  - **USB Serial CLI (`serial_cli`)**: Interactive `115200` baud control & diagnostic shell (`help`).

## Hardware Pinout (Unchanged)

| Function | GPIO |
|---|---|
| Status LED (Blue) | `2` (LEDC PWM) |
| Pink LED | `12` (LEDC PWM, initialized post-boot) |
| Passive Buzzer | `13` (Dedicated 10-bit LEDC timer) |
| Capacitive Touch Plates | `15` (T0 Top), `33` (T1 Left), `32` (T2 Right), `4` (T3 Back) |
| Motor A (Left) PWM / IN1 / IN2 | `25` / `26` / `27` |
| Motor B (Right) PWM / IN1 / IN2 | `14` / `18` / `19` |
| OLED (`SSD1306 128x64` @ `0x3C`) | `21` (SDA), `22` (SCL) @ `400 kHz` |

## Touch Language & On-Robot OLED Menu

- **T0 (`D15`)**: Tap = happy/pet, Double-tap = dance, Hold = affectionate purr.
- **T1 / T2 (`D33` / `D32`)**: Glance left/right; pinch (`T1+T2`) = annoyed retreat.
- **T3 (`D4`)**: Tap = excited wiggle, Long hold = soothe/calm, **Triple-tap = Open/Close On-Robot OLED Menu**.
- **Swipes**: Sweep `T0→T1→T2` (or `T1→T2→T3`) = soothing purr; reverse sweep = playful spin.
- **Hug (`T0+T3`)**: Euphoric heart burst.
- **Inside OLED Menu**: `T1` = Up/Prev, `T2` = Down/Next, `T0` = Select, `T3` = Back/Exit.

## Build & Upload (`arduino-cli`)

Required User Libraries: `Adafruit GFX Library`, `Adafruit SSD1306` (core `esp32:esp32` `3.3.x`).

```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs Noby
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs Noby
```
