# NobyOS 3.4 — Project Context & Carry-Forward Memory (`CONTEXT.md`)

> Drop this file into any new chat to resume working immediately with full context.

## 1. Hardware & Identity
- **Robot:** Noby ESP32 Robot (tank-drive differential wheels, N20 gear motors; heatsink mounted on ESP32)
- **MCU:** `ESP32-D0WD-V3` (revision v3.1, dual-core Xtensa @ 240 MHz, Wi-Fi + Bluetooth/BLE)
- **Board MAC:** `28:05:a5:32:a2:e4`
- **Serial Port:** `/dev/ttyUSB0` (`115200` baud)
- **Partition Scheme:** **`huge_app`** (`3 MB APP / 1 MB SPIFFS`, no Wi-Fi OTA — full BLE + Wi-Fi simultaneously; USB `.bin` flashing supported via `usb_proxy.py`)
- **Required Arduino Libraries:** `Adafruit GFX Library` (1.12.6), `Adafruit SSD1306` (2.5.17), `Adafruit BusIO` (1.17.4), ESP32 core `3.3.11` (all BLE/WiFi/LittleFS/HTTP/mDNS/lwIP built-in)

### Complete Pinout
| Subsystem | Function | GPIO | Notes |
|---|---|---|---|
| **OLED (`SSD1306 128×64` @ `0x3C`)** | SDA / SCL | `21` / `22` | 400 kHz I2C, balanced contrast `184` |
| **Status LED (Blue)** | LEDC PWM | `2` | 5 kHz, 8-bit |
| **Pink LED** | LEDC PWM | `12` | MTDI strapping pin (post-boot init); pulses on **every** touch |
| **Passive Buzzer** | LEDC PWM | `13` | 10-bit; **OFF by default**; Lap = 4 ms pulse; Alarms always ring |
| **Motor A (Left)** | PWMA / AIN1 / AIN2 | `25` / `26` / `27` | TB6612 / Dual H-Bridge (N20 gear motors) |
| **Motor B (Right)** | PWMB / BIN1 / BIN2 | `14` / `18` / `19` | TB6612 / Dual H-Bridge (N20 gear motors) |
| **Optional IMU** | MPU-6050 | `21` / `22` | I2C `0x68` (optional) |

### Touch Plate Wiring & Active Action Mapping (`touch_pins.txt`) — **pending physical verification**
*Recorded order after earlier calibration/swaps; pad labels and mapping still need physical confirmation:*
| Physical Pad (Calibrated) | ESP32 GPIO | Touch Channel | Active Firmware Action (`TOUCH_PINS[]`) |
|---|---|---|---|
| Physical **Left** | `15` | `T3` | **Cheek action** (index `0`, `PL_CHEEK`) |
| Physical **Head** | `4` | `T0` | **Head action** (index `1`, `PL_HEAD`) |
| Physical **Cheek** | `33` | `T8` | **Right action** (index `2`, `PL_RIGHT`) |
| Physical **Right** | `32` | `T9` | **Left action** (index `3`, `PL_LEFT`) |

- Uses ESP32 core `3.x` native **`touch-ng`** (`touchRead()` baselines ~1370–1560) and **`touchSleepWakeUpEnable()`** (NEVER include legacy `<driver/touch_pad.h>` — causes boot abort in core `3.3.11`!).

---

## 2. Exact File Locations & Roles
Project root: `/home/sandeep/.gemini/antigravity/scratch/Noby/`

| File | Purpose |
|---|---|
| `Noby.ino` | Entry point, boot wake cause, Core 1 `loop()` (touch, motors, timers, OLED, Serial CLI, BLE tick, auto-roam), Core 0 `netTask` |
| `config.h` | Pinout, `NOBY_FW_VERSION "3.4.0"`, defaults (`DEFAULT_SLEEP_SEC 0`, `CPU_ACTIVE_MHZ 240`, `JOYSTICK_DEADMAN_MS 700`), includes optional `local_secrets.h` |
| `robot_types.h` / `robot_types.cpp` | Enums (`FaceExpr` incl. `FACE_GIGGLE`, `OledPage`, `CmdType`), structs (`RobotConfig`, `WifiProfile`, `AlarmItem`, `NetDiagState`, `RobotSnapshot`), active `TOUCH_PINS[]` mapping |
| `ble_ctrl.h` / `ble_ctrl.cpp` | Always-on **BLE Nordic UART Service (NUS)** running alongside Wi-Fi (auto-re-advertises on disconnect) |
| `touch_dsp.h` / `touch_dsp.cpp` | Median-filtered adaptive touch DSP, chords (`2s`/`5s`), `Left` 0.8s back hold, `touchSleepWakeUpEnable()` |
| `motion_engine.h` / `motion_engine.cpp` | Slew-limited TB6612 tank driver; X/Y negated in `setManualDrive()` to match physical orientation; `setMicroTank()` capped ±28% / 80–320 ms |
| `audio_led.h` / `audio_led.cpp` | Buzzer OFF by default; `pulseLap4ms()` (exact 4 ms); `pulseSoftChirp()` (roam opt-in); alarm buzzer; blue/pink LED PWM |
| `rtc_clock.h` / `rtc_clock.cpp` | 12-hour AM/PM clock ONLY, `RTC_DATA_ATTR` + EMA ppm drift-AI calibration, `lastSavedEpoch` saved every 10 min (plus sync/manual/sleep), 4 deep-sleep wake alarms, unlimited-lap stopwatch, `HH:MM:SS` countdown |
| `memory_fs.h` / `memory_fs.cpp` | Atomic temp-file LittleFS storage: `/config.json` (`cfgVer: 35`, random 10-char AP password + 6-digit PIN), `/wifi.json` (up to 16 profiles), `/alarms.json`, `/clock.json` |
| `net_diag.h` / `net_diag.cpp` | Auto gateway ICMP ping (`WiFi.gatewayIP()`, fast `inet_pton`), plain HTTP Cloudflare DL+UL speed test, **RAM-only** 24-pt history ring (never written to flash), `setPaused()` during scans |
| `net_cockpit.h` / `net_cockpit.cpp` | Pure `WIFI_AP` Setup AP (`Noby-Setup` / random 10-char AP password, CH6, `19.5 dBm`, `192.168.4.1`), 6-digit PIN auth on HTTP/WS, no Wi-Fi OTA (USB flash only), multi-Wi-Fi strongest-first fallback, mDNS `noby.local`, HTTP `:80` + RFC 6455 WS `:81` (`TCP_NODELAY`, `WiFi.setSleep(false)`), `/api/backup`, `/api/restore`, `/api/speed/*` |
| `oled_ui.h` / `oled_ui.cpp` | Non-overlapping 128×64 UI (readable 30–60 cm): 12h Clock w/ `[AM]/[PM]` pill, cute cartoon cat eyes (`Neutral`, `Happy`, `Giggle`, `Love`, `Wink`, `Curious`, `Surprised`, `Blink`, `Sleepy`), full-screen toast replacement (zero eye overlap), Stopwatch, Countdown, Network w/ vector `↓`/`↑` integer `K`/`M` arrows (no `0.`), Alarms, AP, Alarm Ring, 13-item Menu |
| `serial_cli.h` / `serial_cli.cpp` | Core 1 non-blocking USB serial JSON bridge (`@@JSON@@...`) + fire-and-forget `d <x> <y>` joystick fast path |
| `web_assets.h` | Offline Apple-style frosted-glass Bento Web Cockpit (tabs: `Drive`, `Network`, `Clock`, `Timers`, `System`, `Guide`) |
| `usb_proxy.py` | Zero-dep Python HTTP bridge (`http://127.0.0.1:8080`) over `/dev/ttyUSB0`; serves `INDEX_HTML`, fire-and-forget joystick, `/api/backup`, `/api/restore`, local USB `.bin` flash (`/api/ota` via `esptool`) |
| `touch_pins.txt` | Concise physical + swapped touch pin reference |
| `NobyHardware.md` | Hardware overview doc |
| `legacy/` | Preserved Noby 2.0 `brain_ai.*` and `groq_ai.*` (excluded from Arduino compilation) |
| `local_secrets.h` | **GITIGNORED & EXCLUDED FROM ZIP** — local Wi-Fi seed credentials |

---

## 3. Build & Flash Commands (`huge_app`)
```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sandeep/.gemini/antigravity/scratch/Noby
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sandeep/.gemini/antigravity/scratch/Noby
```
Start USB localhost bridge (no Wi-Fi/AP isolation needed):
```bash
python3 /home/sandeep/.gemini/antigravity/scratch/Noby/usb_proxy.py
# Open http://127.0.0.1:8080
```
*Note: Always stop `usb_proxy.py` before flashing over `/dev/ttyUSB0`.*

---

## 4. BLE Nordic UART Service (NUS)
- **Device Name:** `Noby` (always advertising when `bleEnabled == true`)
- **Service UUID:** `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`
- **RX (Write):** `6E400002-B5A3-F393-E0A9-E50E24DCCA9E`
- **TX (Notify ~1 Hz JSON):** `6E400003-B5A3-F393-E0A9-E50E24DCCA9E`
- **Commands:** `d <x> <y>`, `stop`, `happy`, `giggle`, `love`, `wink`, `say <text>`, `sw go|lap|rst`, `cd <h> <m> <s>`, `cd go|rst`, `alarm stop|test`, `ap`, `connect`, `sleep`, or JSON `{"c":"..."}`

---

## 5. Touch Gestures & OLED Menu
- **Every touch:** Pink LED (`GPIO 12`) flashes (`pinkLedOnTouch: true`).
- **`Left` hold `0.8 s`:** Always **Back** (closes Menu / exits any page → Cat Eyes; from Cat Eyes → opens Menu).
- **`Cheek + Head` hold `2 s`:** Reset Stopwatch or Countdown.
- **`Left + Right` hold `2 s`:** Connect strongest saved Wi-Fi.
- **`Left + Right` hold `5 s`:** Force Setup AP (`Noby-Setup` / random 10-char AP password, CH6, `19.5 dBm`, `192.168.4.1`; 6-digit PIN shown on OLED/serial).
- **`Head` double-tap:** Jump straight to Stopwatch.
- **Cat Eyes:** `Cheek` = Happy/Giggle + wiggle, `Head` = Clock, `Left`/`Right` = glance.
- **Stopwatch:** `Cheek` = Start/Stop, `Head` = Lap (**4 ms buzz**).
- **Countdown:** `Cheek` = Start/Stop, `Head` = Cycle presets `5m → 10m → 20m → 30m → 1h`.
- **Menu items (13):** `Clock`, `Cat Eyes`, `Stopwatch`, `Reset SW`, `Countdown`, `Reset Timer`, `Network`, `Alarms`, `Speed Test`, `Roam On/Off`, `BT On/Off`, `Sleep Now`, `Setup AP`.

---

## 6. Key Defaults & Design Decisions
- **Buzzer:** `OFF` by default (`buzzerEnabled: false`); Lap = `4 ms` pulse; Alarms always ring.
- **Sleep Timeout:** `0` (`Never`); alarms & manual Sleep Now still trigger deep sleep + touchpad/timer wake.
- **Clock:** 12-hour AM/PM only, IST `+05:30` (`tzOffsetSec: 19800`), NTP `pool.ntp.org` + learned RTC `rtcScale` (observed `~0.9992`).
- **Auto-Roam:** `autoRoamEnabled: true`, `roamMoveEnabled: false` (OFF by default; opt-in, 15–30 cm cap), `roamBuzzerEnabled: false`, `happyWiggleEnabled: true`, `roamIntervalMin: 1`, `roamMaxMovesDay: 24`.
- **Network:** Auto-pings `WiFi.gatewayIP()`; RAM-only 24-pt history graphs; no speed results written to flash; compact integer `K`/`M` arrows (no `0.`).
- **Why not Blood (`anomalyco/blood`)?** Blood has no `xtensa-esp32-elf` target (supports x86_64/arm64/wasm32 only) and is pre-alpha.
- **Motor power note:** Motors were manually disconnected during bench testing; TB6612 code + joystick + Emergency STOP are intact and ready when power is connected.
- **Network note:** Default laptop Wi-Fi during development was `natureveda1` (`192.168.31.0/24`, router `192.168.31.1`, robot got `192.168.31.137`, mDNS `noby.local`). Store Wi-Fi credentials locally in `local_secrets.h` (never commit/zip).
