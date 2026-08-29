# Noby — ESP32 Robot with Onboard Adaptive Learning

## Board & Tools

- **Board**: ESP32 Dev Module (or any ESP32)
- **Partition Scheme**: Default (or "Minimal SPIFFS" / "No OTA").  
  NVS is used for long-term memory; only a few KB are required.
- **Arduino IDE**: Open `Noby.ino` from the `Noby/` folder. All `.h` / `.cpp` files in the same folder are compiled automatically.

## Required Libraries

Install via Library Manager if not already present:

- Adafruit GFX Library
- Adafruit SSD1306

(WiFi, WebServer, Wire, Preferences ship with the ESP32 Arduino core.)

## What was added

1. **Lightweight onboard learner** (`learner.h/.cpp`)  
   Tiny 12→8→6 feed-forward network, weights stored as `int8_t` (≈1 KB).  
   Online delta-rule + Hebbian updates after every significant touch / web interaction.  
   Directly biases autonomous motor actions (wander / spin / nudge / dance / explore / retreat).

2. **Two-tier memory** (`memory_store.h/.cpp`)  
   - RAM ring buffer of the last 64 events.  
   - NVS persistence of learner weights + long-term traits (avg happiness, “annoyed by dual-touch” flag, etc.).  
   Auto-saves every 60 s.

3. **New moods**: `MOOD_CONTENT`, `MOOD_JEALOUS` (produced by trait + emotion interaction).

4. **OLED text messages** — short canned phrases shown on a cooldown according to mood.

5. **Web UI** — “Reset Memory” button (with confirm dialog) that wipes learned weights & traits while preserving the buzzer setting.  
   `/status` now also reports learner train-step count and current preferred action bias.

## Pinout (unchanged)

| Function       | GPIO |
|----------------|------|
| Status LED     | 2    |
| Pink LED       | 12   |
| Buzzer         | 13   |
| Touch plates   | 15, 33, 32, 4 |
| Motor A PWM/IN | 25 / 26 / 27 |
| Motor B PWM/IN | 14 / 18 / 19 |
| OLED I2C       | 21 (SDA), 22 (SCL) |

## Wi-Fi

AP SSID: `Noby`  
Password: `12345678`  
Open the IP shown on Serial / OLED after boot.

## Notes

- The learner is deliberately tiny so inference fits inside the existing 50 Hz consciousness tick.
- No external ML frameworks; pure integer MAC + a few floats.
- Source size is a few dozen KB. The 1–2 MB figure people sometimes quote refers to a compiled binary with assets, not this source tree.
