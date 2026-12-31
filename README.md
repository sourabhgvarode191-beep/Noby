# NobyOS 3.4.0 — Noby ESP32 Robot Firmware

Firmware for the **Noby ESP32 Robot** running on an **ESP32-D0WD-V3** with the Arduino ESP32 core **3.3.11** and the **`huge_app`** partition scheme (3 MB application partition, allowing BLE + Wi-Fi simultaneously).

## Hardware & Build Target

| Item | Detail |
|---|---|
| MCU | ESP32-D0WD-V3 (ESP32 Dev Module) |
| Arduino core | ESP32 core `3.3.11` |
| Partition scheme | `huge_app` (3 MB APP; **no Wi-Fi OTA**) |
| Display | SSD1306 128×64 OLED @ I2C `0x3C`, 400 kHz (SDA `21`, SCL `22`) |
| Motors | TB6612 dual H-bridge tank drive (Motor A left, Motor B right) |
| LEDs | Status LED (Blue) `GPIO 2`, Pink LED `GPIO 12` (post-boot init) |
| Buzzer | Passive buzzer `GPIO 13` — **OFF by default** |
| Touch | 4 capacitive plates on `GPIO 33`, `4`, `32`, `15` |
| Serial | `/dev/ttyUSB0` @ `115200` baud |

## Core Behavior

- **Runtime timing:** 10 ms control tick (`CTRL_TICK_MS`), 40 ms OLED refresh (`OLED_TICK_MS`), 120 ms telemetry tick (`TELEMETRY_TICK_MS`), 240 MHz active CPU (`CPU_SLEEP_MHZ 80` on sleep shutdown). Sleep timeout defaults to `0` (never automatic sleep; manual Sleep Now and alarms still enter deep sleep).
- **Display:** 128×64 SSD1306 UI with 12-hour AM/PM clock, cartoon cat-eye expressions, toasts, Stopwatch, Countdown, Network diagnostics, Alarms, Setup AP info, and a 13-item OLED menu. Default contrast `184`; idle dimming after 60 s.
- **Audio & alarms:** Buzzer is **OFF by default** (`buzzerEnabled: false`). Stopwatch **lap always emits a 4 ms tick**. Alarms **always ring** regardless of the buzzer setting, **auto-stop after 60 s**, and can be **snoozed for 5 minutes** (tap to snooze, hold `0.8 s` to stop).
- **Clock & alarms:** 12-hour AM/PM clock with default **IST `+05:30`** (`tzOffsetSec: 19800`), NTP `pool.ntp.org` with fallback `time.google.com`. Time sync is accepted via the **SNTP callback** (`sntp_set_time_sync_notification_cb`); awake time uses the monotonic timer, and deep-sleep RC drift is corrected with a learned **drift scale** persisted in `/clock.json`. Clock state persists every **10 minutes** plus on sync, manual set, and before sleep. Up to 4 alarms with deep-sleep timer wake.
- **Motor drive:** TB6612 tank-drive with slew limiting (`MOTOR_SLEW_STEP 10`), reverse dead-time (`MOTOR_REV_DEAD_MS 40`), anti-stiction kick (`MOTOR_KICK_MS 22`), and joystick deadman auto-stop (`JOYSTICK_DEADMAN_MS 700`).
- **Auto-roam:** `autoRoamEnabled: true` by default, but **roam movement is OFF by default** (`roamMoveEnabled: false`) for desk/drop safety. When enabled, movement is capped to tiny 15–30 cm micro-tank wiggles (`±28%` max, 80–320 ms), silent by default (`roamBuzzerEnabled: false`), with `happyWiggleEnabled: true`, 1-minute interval, and 24 moves/day max.
- **Touch mapping:** 4 plates (`T0–T3` on `GPIO 4`, `33`, `32`, `15`). Active firmware action mapping is in `TOUCH_PINS[]` / `touch_pins.txt`; **physical pad labels are pending physical confirmation** (see table below). Uses ESP32 core 3.x native `touch-ng` with median filtering, adaptive baselines, and `touchSleepWakeUpEnable()`.

## Pinout

| Function | GPIO |
|---|---|
| Status LED (Blue) | `2` (LEDC PWM) |
| Pink LED | `12` (LEDC PWM, initialized post-boot; pulses on every touch) |
| Passive Buzzer | `13` (LEDC PWM, OFF by default) |
| OLED SSD1306 128×64 @ `0x3C` | SDA `21`, SCL `22` @ 400 kHz |
| Motor A (Left) PWMA / AIN1 / AIN2 | `25` / `26` / `27` |
| Motor B (Right) PWMB / BIN1 / BIN2 | `14` / `18` / `19` |
| Touch plates | `33` (T8), `4` (T0), `32` (T9), `15` (T3) |
| Optional IMU MPU-6050 | I2C bus (`21` / `22`), probe `0x68` |

### Touch Plate Mapping (pending physical confirmation)

| GPIO | Touch channel | Physical pad label (recorded) | Active firmware action (`TOUCH_PINS[]`) |
|---|---|---|---|
| `15` | `T3` | Left | Cheek action (`PL_CHEEK`, index 0) |
| `4` | `T0` | Head | Head action (`PL_HEAD`, index 1) |
| `33` | `T8` | Cheek | Right action (`PL_RIGHT`, index 2) |
| `32` | `T9` | Right | Left action (`PL_LEFT`, index 3) |

> Physical pad labels and action mapping above are **pending physical verification** on the assembled robot.

## Touch Gestures & OLED Menu

- **Every touch:** Pink LED (`GPIO 12`) pulses (`pinkLedOnTouch: true`).
- **Left hold `0.8 s`:** Back — closes Menu / exits any page to Cat Eyes; from Cat Eyes opens Menu.
- **Cheek + Head hold `2 s`:** Reset Stopwatch (or Countdown when on the Countdown page).
- **Left + Right hold `2 s`:** Connect strongest saved Wi-Fi (release after 2 s); **hold `5 s`:** Force Setup AP.
- **Cat Eyes page:** Cheek = happy/giggle + wiggle, Head = Clock, Left/Right = glance left/right.
- **Stopwatch page:** Cheek = start/stop, Head = lap (**4 ms buzz**), Left = Clock, Right = Countdown.
- **Countdown page:** Cheek = start/stop, Head = cycle presets `5m → 10m → 20m → 30m → 1h`, Left = Stopwatch, Right = Network.
- **Clock/other pages:** Head tap opens the OLED Menu; Left/Right cycle pages.
- **Inside OLED Menu:** Left = Up/Prev, Right = Down/Next, Cheek or Head = Select, Left hold = Back/Exit.
- **Menu items (13):** `Clock`, `Cat Eyes`, `Stopwatch`, `Countdown`, `Alarms`, `Network`, `Speed Test`, `Reset SW`, `Reset Timer`, `Roam On/Off`, `BT On/Off`, `Setup AP`, `Sleep Now`.

## Connectivity & Security

- **Wi-Fi STA:** Up to 16 saved profiles in `/wifi.json`, strongest-first fallback, automatic NTP sync on connect, background gateway ping diagnostics, and Cloudflare download/upload speed test.
- **Setup AP:** `Noby-Setup` @ `192.168.4.1` (channel 6, 19.5 dBm), captive DNS portal, mDNS `noby.local`. On first boot (or migration) a **random 10-character AP password** and a **6-digit device PIN** are generated and stored in `/config.json`; both are shown on the OLED **Setup AP** page and in the serial boot log (`[SEC]`). Secrets are masked as `****` in HTTP/WebSocket/serial snapshots and backups.
- **Auth:** HTTP `:80`, WebSocket `:81`, and BLE NUS require the **6-digit PIN** (`X-Noby-Pin` / WS `{"c":"auth","pin":"..."}`). Five failed attempts trigger a temporary 15-second lockout.
- **BLE NUS:** Always-on BLE Nordic UART Service (when `bleEnabled: true`) alongside Wi-Fi, advertising as `Noby`, with LE Secure Connections MITM pairing using the same 6-digit PIN. UUIDs: Service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, RX `6E400002-...`, TX `6E400003-...`. Commands include `d <x> <y>`, `stop`, `happy`, `giggle`, `love`, `wink`, `say <text>`, `sw go|lap|rst`, `cd <h> <m> <s>`, `cd go|rst`, `alarm stop|test`, `ap`, `connect`, `sleep`, or JSON `{"c":"..."}`.
- **USB Proxy Cockpit:** `usb_proxy.py` serves the same offline Web Cockpit at **`http://127.0.0.1:8080`** over `/dev/ttyUSB0` with no Wi-Fi/AP needed. It supports live status/config/alarms, joystick, backup/restore, and local USB `.bin` flashing via `esptool` (`/api/ota`).
- **No Wi-Fi OTA:** Wi-Fi OTA is removed under the `huge_app` 3 MB partition so full BLE + Wi-Fi can run simultaneously. Firmware updates are via USB: `arduino-cli upload`, or the USB proxy's local `.bin` flash.

## LittleFS Storage

All files use atomic temp-file + rename writes.

| File | Contents |
|---|---|
| `/config.json` | Device config, **`cfgVer: 35`** — name, AP SSID/random password, 6-digit PIN, ping/speed settings, timezone/NTP, sleep timeout, OLED contrast, buzzer, touch sensitivity, pink LED, BLE, invert, roam settings, motor PWM/trim/max speed, first-boot flag |
| `/wifi.json` | Up to 16 saved Wi-Fi profiles (passwords masked when exported) |
| `/alarms.json` | Up to 4 alarms |
| `/clock.json` | RTC drift persistence: `rtcScale`, `lastNtpEpoch`, `lastSavedEpoch`, `syncCount`, `lastErrMs` |

## Build & Upload (`arduino-cli`, `huge_app`)

Required User Libraries: `Adafruit GFX Library`, `Adafruit SSD1306` (with `Adafruit BusIO`) on ESP32 core `3.3.11`.

```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sandeep/.gemini/antigravity/scratch/Noby
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sandeep/.gemini/antigravity/scratch/Noby
```

USB localhost cockpit (stop it before flashing over `/dev/ttyUSB0`):

```bash
python3 /home/sandeep/.gemini/antigravity/scratch/Noby/usb_proxy.py
# Open http://127.0.0.1:8080
```
