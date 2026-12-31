# Noby Robot — Hardware Reference (`NobyOS 2.0`)

Hardware summary extracted directly from the `Noby` firmware (`config.h`, `README.md`) and the connected ESP32 upload output.

## 1. Microcontroller (MCU)
- **Chip:** `ESP32-D0WD-V3` (revision v3.1)
- **Board Target:** `ESP32 Dev Module` (`esp32:esp32:esp32:PartitionScheme=min_spiffs`)
- **CPU:** Dual-core Xtensa @ 240 MHz + LP core
- **Wireless:** Wi-Fi + Bluetooth
- **Flash / RAM Usage (NobyOS 2.0):** 1,330,662 bytes (67% of 1,966,080 max) / 59,056 bytes global RAM (18% of 327,680 max)
- **MAC Address (connected unit):** `28:05:a5:32:a2:e4`
- **Serial Interface:** USB-to-Serial (`/dev/ttyUSB0`, `115200` baud CLI)

## 2. Complete Pinout

| Subsystem | Component / Function | ESP32 GPIO | Notes |
|---|---|---|---|
| **Display** | SSD1306 OLED (128×64, I2C `0x3C`) — SDA | `21` | 400 kHz Fast I2C |
| **Display** | SSD1306 OLED (128×64, I2C `0x3C`) — SCL | `22` | 400 kHz Fast I2C |
| **LEDs** | Status LED (Blue) | `2` | LEDC PWM |
| **LEDs** | Pink LED | `12` | LEDC PWM; MTDI boot strapping pin (initialized post-boot) |
| **Audio** | Passive Buzzer | `13` | Dedicated 10-bit LEDC timer (pitch-glide / RTTTL synth) |
| **Touch** | `Cheek` (verified via OLED calibration) | `33` | Touch plate (saved in `/touch_map.json`) |
| **Touch** | `Head` (verified via OLED calibration) | `4` | Touch plate (saved in `/touch_map.json`) |
| **Touch** | `Right` (verified via OLED calibration) | `32` | Touch plate (saved in `/touch_map.json`) |
| **Touch** | `Left` (verified via OLED calibration) | `15` | Touch plate (saved in `/touch_map.json`) |
| **Motor A (Left)** | `PWMA` | `25` | Speed PWM (TB6612 / Dual H-Bridge) |
| **Motor A (Left)** | `AIN1` | `26` | Direction IN1 |
| **Motor A (Left)** | `AIN2` | `27` | Direction IN2 |
| **Motor B (Right)** | `PWMB` | `14` | Speed PWM (TB6612 / Dual H-Bridge) |
| **Motor B (Right)** | `BIN1` | `18` | Direction IN1 |
| **Motor B (Right)** | `BIN2` | `19` | Direction IN2 |
| **Optional IMU** | MPU-6050 (safe I2C probe) | `21` / `22` | Optional; probed at I2C address `0x68` |

## 3. Motors & Drive Subsystem
- **Driver IC:** `TB6612` / Dual H-Bridge (PWM + IN1/IN2 per channel)
- **Motors:** Two DC gear motors (Left = Motor A, Right = Motor B) — N20 gear motors noted in your hardware setup *(motor model itself is not hardcoded in firmware)*
- **Safety & Physics Parameters:**
  - `JOYSTICK_DEADMAN_MS`: `380 ms` (auto-stop if drive stream drops)
  - `MOTOR_SLEW_STEP`: `9` (max PWM/% step per 10 ms tick)
  - `MOTOR_REV_DEAD_MS`: `40 ms` (zero-crossing coast before polarity flip)
  - `MOTOR_KICK_MS`: `25 ms` (anti-stiction kick pulse from rest)

## 4. Capacitive Touch Plates
- **Count:** 4 plates (`T0`–`T3`) on GPIOs `15`, `33`, `32`, `4`
- **DSP Timing:**
  - Tap max: `380 ms`
  - Multi-tap window: `340 ms`
  - Long hold: `1100 ms`
  - Deep hold: `2800 ms`
  - Swipe window: `460 ms`

## 5. Display (OLED)
- **Controller:** `SSD1306`
- **Resolution:** `128 × 64` pixels
- **Interface:** I2C @ `400 kHz`, address `0x3C` (SDA `21`, SCL `22`)
- **Refresh Rate:** ~28 FPS (`OLED_TICK_MS = 35 ms`)

## 6. Storage (On-Chip Flash via LittleFS)
- `/config.json` — Wi-Fi & Groq API settings
- `/brain.bin` — Checksummed RL brain state (autosaved every `45 s`)
- `/macros/*.json` — Up to 16 choreography macros (max 16 steps each)
- `/journal.jsonl` — Rotating journal log (max `24,576` bytes)
