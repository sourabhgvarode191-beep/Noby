# Noby Robot — Hardware Reference (`NobyOS 3.4.0`)

Hardware summary extracted from the `NobyOS 3.4.0` firmware (`config.h`, `robot_types.cpp`, `memory_fs.cpp`) and the connected ESP32 unit.

## 1. Microcontroller (MCU)
- **Chip:** `ESP32-D0WD-V3` (revision v3.1, dual-core Xtensa @ 240 MHz + LP core)
- **Board Target:** `ESP32 Dev Module` — **`huge_app`** partition scheme (3 MB APP partition; no Wi-Fi OTA)
- **Arduino Core:** ESP32 core `3.3.11`
- **Wireless:** Wi-Fi + Bluetooth/BLE (BLE NUS runs alongside Wi-Fi under `huge_app`)
- **MAC Address (connected unit):** `28:05:a5:32:a2:e4`
- **Serial Interface:** USB-to-Serial (`/dev/ttyUSB0`, `115200` baud CLI + `@@JSON@@` bridge)

## 2. Complete Pinout

| Subsystem | Component / Function | ESP32 GPIO | Notes |
|---|---|---|---|
| **Display** | SSD1306 128×64 OLED (I2C `0x3C`) — SDA | `21` | 400 kHz Fast I2C (`I2C_FAST_CLOCK_HZ`) |
| **Display** | SSD1306 128×64 OLED (I2C `0x3C`) — SCL | `22` | 400 kHz Fast I2C |
| **LEDs** | Status LED (Blue) | `2` | LEDC PWM |
| **LEDs** | Pink LED | `12` | LEDC PWM; MTDI strapping pin (initialized post-boot); pulses on every touch |
| **Audio** | Passive Buzzer | `13` | LEDC PWM; OFF by default; latches 4 ms lap pulse and alarms |
| **Touch** | Touch plate — `GPIO 33` | `33` | Touch channel `T8`; active firmware action = Right (`PL_RIGHT`); physical pad label pending confirmation |
| **Touch** | Touch plate — `GPIO 4` | `4` | Touch channel `T0`; active firmware action = Head (`PL_HEAD`); physical pad label pending confirmation |
| **Touch** | Touch plate — `GPIO 32` | `32` | Touch channel `T9`; active firmware action = Left (`PL_LEFT`); physical pad label pending confirmation |
| **Touch** | Touch plate — `GPIO 15` | `15` | Touch channel `T3`; active firmware action = Cheek (`PL_CHEEK`); physical pad label pending confirmation |
| **Motor A (Left)** | `PWMA` | `25` | Speed PWM (TB6612 dual H-bridge) |
| **Motor A (Left)** | `AIN1` / `AIN2` | `26` / `27` | Direction control |
| **Motor B (Right)** | `PWMB` | `14` | Speed PWM (TB6612 dual H-bridge) |
| **Motor B (Right)** | `BIN1` / `BIN2` | `18` / `19` | Direction control |
| **Optional IMU** | MPU-6050 (optional I2C probe at `0x68`) | `21` / `22` | Shared I2C bus |

### Touch Mapping Notes
- Four plates on `GPIO 33` (`T8`), `4` (`T0`), `32` (`T9`), `15` (`T3`), using ESP32 core 3.x native `touch-ng` and `touchSleepWakeUpEnable()` for deep-sleep wake.
- Current physical pad labels recorded in `touch_pins.txt`: `GPIO 15` = Left, `GPIO 4` = Head, `GPIO 33` = Cheek, `GPIO 32` = Right.
- Current active firmware mapping in `TOUCH_PINS[]` (`robot_types.cpp`): `GPIO 15` → Cheek action, `GPIO 4` → Head action, `GPIO 33` → Right action, `GPIO 32` → Left action.
- **Touch pad labels/action mapping are pending physical verification.**

## 3. Motors & Drive Subsystem
- **Driver IC:** `TB6612` dual H-bridge (PWM + IN1/IN2 per channel)
- **Motors:** Two DC gear motors (Left = Motor A, Right = Motor B; N20 gear motors)
- **Drive Behavior:** Tank-drive differential; X/Y joystick axes negated in `setManualDrive()` to match physical orientation; `setMicroTank()` capped to `±28%` for `80–320 ms`.
- **Constants from `config.h`:**
  - `JOYSTICK_DEADMAN_MS`: `700 ms` (auto-stop if drive stream drops)
  - `MOTOR_SLEW_STEP`: `10` (max PWM/% step per 10 ms control tick)
  - `MOTOR_REV_DEAD_MS`: `40 ms` (zero-crossing coast before polarity flip)
  - `MOTOR_KICK_MS`: `22 ms` (anti-stiction kick pulse from rest)
- **Config defaults (`/config.json`):** `motorMinPwmA/B = 55`, `motorTrimA/B = 0`, `maxSpeedPct = 90`, `invertMotors = false`.

## 4. Capacitive Touch Plates
- **Count:** 4 plates (`TOUCH_COUNT = 4`)
- **DSP:** Median-filtered adaptive baselines, release hysteresis, `15 s` stuck-pad recovery
- **Constants from `config.h`:**
  - `TOUCH_TAP_MAX_MS`: `380 ms`
  - `TOUCH_MULTITAP_MS`: `340 ms`
  - `TOUCH_BACK_HOLD_MS`: `800 ms` (Left hold = Back)
  - `TOUCH_CHORD_2S_MS`: `2000 ms` (Cheek+Head reset; Left+Right Wi-Fi connect on release)
  - `TOUCH_CHORD_5S_MS`: `5000 ms` (Left+Right Force Setup AP)
  - `TOUCH_DEFAULT_SENS`: `84` (`touchSensPct`, clamped 50–94 in firmware)

## 5. Display (OLED)
- **Controller:** `SSD1306`
- **Resolution:** `128 × 64` pixels
- **Interface:** I2C @ `400 kHz`, address `0x3C` (SDA `21`, SCL `22`)
- **Contrast:** default `184` (`DEFAULT_OLED_CONTRAST`); dims after 60 s idle
- **Refresh:** `OLED_TICK_MS = 40 ms` (~25 FPS)

## 6. Timing & Power Constants (`config.h`)
- `CTRL_TICK_MS`: `10 ms`
- `OLED_TICK_MS`: `40 ms`
- `TELEMETRY_TICK_MS`: `120 ms`
- `CPU_ACTIVE_MHZ`: `240` (steady while Wi-Fi/UI active)
- `CPU_SLEEP_MHZ`: `80` (sleep shutdown)
- `DEFAULT_SLEEP_SEC`: `0` (never auto-sleep; manual Sleep Now / alarms only)
- `OLED_DIM_LEAD_MS`: `8000 ms`
- `WAKE_CLOCK_SPLASH_MS`: `5000 ms`

## 7. Audio, LEDs, Clock & Alarms
- **Buzzer:** OFF by default (`buzzerEnabled: false`), `buzzerVolume: 70`; Stopwatch lap always emits a `4 ms` pulse; alarms always ring regardless of buzzer setting.
- **Alarms:** Up to 4 (`MAX_ALARMS = 4`); always ring, auto-stop after `60 s`, snooze `5 min` (tap) / stop (hold `0.8 s`); deep-sleep timer wake supported.
- **Clock:** 12-hour AM/PM only; default IST `+05:30` (`tzOffsetSec = 19800`); NTP `pool.ntp.org` (fallback `time.google.com`) accepted via SNTP callback; learned deep-sleep drift scale persisted in `/clock.json`; clock anchor persisted every 10 minutes plus sync/manual/sleep events.
- **LEDs:** Blue `GPIO 2`, Pink `GPIO 12` (pulses on every touch when `pinkLedOnTouch: true`).

## 8. Connectivity & Security
- **Setup AP:** `Noby-Setup` @ `192.168.4.1` (channel 6, 19.5 dBm), captive DNS, mDNS `noby.local`; random 10-character AP password generated on first boot/migration.
- **Device PIN:** random 6-digit PIN; required for HTTP/WebSocket auth (`X-Noby-Pin` / WS `auth`) and BLE NUS MITM pairing. PIN and AP password are shown on the OLED Setup AP page and serial boot log, masked in API/backup output.
- **BLE NUS:** Always-on when `bleEnabled: true`, device name `Noby`, Nordic UART Service UUID `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` (RX `6E400002-...`, TX `6E400003-...`), LE Secure Connections MITM pairing.
- **USB Proxy Cockpit:** `usb_proxy.py` serves HTTP at `127.0.0.1:8080` over `/dev/ttyUSB0` and can flash a local `.bin` via `esptool`.
- **Firmware Updates:** **No Wi-Fi OTA** (removed for `huge_app` 3 MB so BLE + Wi-Fi coexist). Use `arduino-cli upload` or USB proxy local `.bin` flash.

## 9. Storage (On-Chip Flash via LittleFS)
Atomic temp-file + rename writes for all files:
- `/config.json` — config with **`cfgVer: 35`** (random AP password, 6-digit PIN, network, clock, buzzer, touch, roam, motor settings)
- `/wifi.json` — up to 16 saved Wi-Fi profiles
- `/alarms.json` — up to 4 alarms
- `/clock.json` — RTC drift persistence (`rtcScale`, `lastNtpEpoch`, `lastSavedEpoch`, `syncCount`, `lastErrMs`)
