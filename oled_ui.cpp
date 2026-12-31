#include "oled_ui.h"
#include "rtc_clock.h"
#include <Wire.h>
#include <math.h>
#include <string.h>

OledUi oledUi;

static const char* const MENU_LABELS[MA_COUNT - 1] = {
  "Clock",
  "Cat Eyes",
  "Stopwatch",
  "Countdown",
  "Alarms",
  "Network",
  "Speed Test",
  "Reset SW",
  "Reset Timer",
  "Roam On/Off",
  "BT On/Off",
  "Setup AP",
  "Sleep Now"
};

bool OledUi::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(I2C_FAST_CLOCK_HZ);
  _ok = _disp.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR);
  if (!_ok) {
    Serial.println("[OLED] SSD1306 not found at 0x3C");
    return false;
  }
  _off = false;
  _dimmed = false;
  _disp.setTextWrap(false);
  _disp.ssd1306_command(SSD1306_DISPLAYON);
  applyContrast(_cfg ? _cfg->oledContrast : DEFAULT_OLED_CONTRAST);
  _disp.clearDisplay();
  _disp.display();
  memcpy(_prevBuf, _disp.getBuffer(), sizeof(_prevBuf));
  _prevBufValid = true;
  _nextBlink = millis() + 2500;
  _nextWander = millis() + 1800;
  _fpsWinMs = millis();
#ifdef ESP32
  // Dedicated low-priority render task owns _disp.display()-equivalent I2C
  // writes from here on; loop()/flushIfDirty() only snapshots + signals.
  _stopTask = false;
  if (!_txSem) _txSem = xSemaphoreCreateBinary();
  if (!_i2cMutex) _i2cMutex = xSemaphoreCreateMutex();
  if (_txSem && _i2cMutex && !_txTask) {
    xTaskCreatePinnedToCore(oledTaskEntry, "oledTask", 3072, this, 0, &_txTask, 1);
  }
#endif
  return true;
}

void OledUi::applyContrast(uint8_t val) {
  if (!_ok || val == _appliedContrast) return;
  _appliedContrast = val;
#ifdef ESP32
  // Serialize with the render task's Wire transfers (it holds _i2cMutex
  // while writing a frame). Null before begin() creates it.
  bool locked = false;
  if (_i2cMutex) locked = (xSemaphoreTake(_i2cMutex, portMAX_DELAY) == pdTRUE);
  _disp.ssd1306_command(SSD1306_SETCONTRAST);
  _disp.ssd1306_command(val);
  if (locked) xSemaphoreGive(_i2cMutex);
#else
  _disp.ssd1306_command(SSD1306_SETCONTRAST);
  _disp.ssd1306_command(val);
#endif
}

void OledUi::setDimmed(bool dim) {
  if (_dimmed == dim || !_ok) return;
  _dimmed = dim;
  if (dim) applyContrast(18);
  else     applyContrast(_cfg ? _cfg->oledContrast : DEFAULT_OLED_CONTRAST);
}

void OledUi::powerOffForSleep() {
  if (!_ok) return;
  _off = true;  // tick() early-returns from here: no new frames/flushes
#ifdef ESP32
  // Pause the render task cleanly before touching the display ourselves:
  // _stopTask makes it skip/exit any not-yet-started transfer, and taking
  // _i2cMutex blocks until an in-flight (~23 ms) transfer finishes.
  _stopTask = true;
  if (_txSem) xSemaphoreGive(_txSem);  // wake it so it observes _stopTask
  if (_i2cMutex) xSemaphoreTake(_i2cMutex, portMAX_DELAY);
#endif
  _disp.clearDisplay();
  _disp.display();
  _disp.ssd1306_command(SSD1306_DISPLAYOFF);
  _prevBufValid = false;
#ifdef ESP32
  portENTER_CRITICAL(&_txMux);
  _txPending = false;
  portEXIT_CRITICAL(&_txMux);
  if (_i2cMutex) xSemaphoreGive(_i2cMutex);
#endif
}

void OledUi::flushIfDirty() {
  if (_prevBufValid && memcmp(_disp.getBuffer(), _prevBuf, sizeof(_prevBuf)) == 0) return;
  memcpy(_prevBuf, _disp.getBuffer(), sizeof(_prevBuf));
  _prevBufValid = true;
#ifdef ESP32
  // Offload the blocking I2C transfer: snapshot under _txMux and signal.
  // (Binary semaphore: bursts coalesce to the newest frame in _txBuf.)
  portENTER_CRITICAL(&_txMux);
  memcpy(_txBuf, _prevBuf, sizeof(_txBuf));
  _txPending = true;
  portEXIT_CRITICAL(&_txMux);
  if (_txSem) xSemaphoreGive(_txSem);
#else
  _disp.display();
#endif
}

#ifdef ESP32
void OledUi::oledTaskEntry(void* arg) {
  static_cast<OledUi*>(arg)->runTxLoop();
}

void OledUi::runTxLoop() {
  while (!_stopTask) {
    if (xSemaphoreTake(_txSem, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    if (_stopTask) break;
    // Snapshot the newest frame locally; loop() may overwrite _txBuf next tick.
    uint8_t local[SCREEN_WIDTH * SCREEN_HEIGHT / 8];
    portENTER_CRITICAL(&_txMux);
    if (!_txPending) {
      portEXIT_CRITICAL(&_txMux);
      continue;
    }
    memcpy(local, _txBuf, sizeof(local));
    _txPending = false;
    portEXIT_CRITICAL(&_txMux);
    if (_stopTask) break;
    // The task alone writes frames; _i2cMutex lets powerOffForSleep() wait
    // out an in-flight transfer, and loop-side commands queue behind it.
    xSemaphoreTake(_i2cMutex, portMAX_DELAY);
    if (!_stopTask) writeFrame(local);
    xSemaphoreGive(_i2cMutex);
  }
  _txTask = nullptr;
  vTaskDelete(nullptr);
}

// SSD1306 I2C equivalent of Adafruit_SSD1306::display() over a caller-owned
// snapshot (not _disp's buffer), so the task never races loop()-side drawing
// into _disp. Addressing via _disp.ssd1306_command, data via Wire in
// 32-byte chunks (0x40 = data) as the Adafruit driver does.
void OledUi::writeFrame(const uint8_t* buf) {
  _disp.ssd1306_command(SSD1306_PAGEADDR);
  _disp.ssd1306_command(0);
  _disp.ssd1306_command((SCREEN_HEIGHT / 8) - 1);
  _disp.ssd1306_command(SSD1306_COLUMNADDR);
  _disp.ssd1306_command(0);
  _disp.ssd1306_command(SCREEN_WIDTH - 1);
  const uint16_t count = SCREEN_WIDTH * SCREEN_HEIGHT / 8;
  uint16_t off = 0;
  while (off < count) {
    uint16_t chunk = count - off;
    if (chunk > 32) chunk = 32;
    Wire.beginTransmission(OLED_I2C_ADDR);
    Wire.write((uint8_t)0x40);
    for (uint16_t i = 0; i < chunk; i++) Wire.write(buf[off + i]);
    Wire.endTransmission();
    off += chunk;
  }
}
#endif

void OledUi::setPage(OledPage p) {
  if (p < PAGE_COUNT) {
    _page = p;
    if (p != PAGE_MENU) _menuActive = false;
  }
}

void OledUi::enterMenu() {
  _menuActive = true;
  _page = PAGE_MENU;
}

void OledUi::exitMenu() {
  _menuActive = false;
  _page = PAGE_FACE;
}

void OledUi::moveMenu(int delta) {
  const int count = MA_COUNT - 1;
  int next = ((int)_menuCursor + delta) % count;
  if (next < 0) next += count;
  _menuCursor = (uint8_t)next;
}

MenuActionId OledUi::selectMenu() {
  return (MenuActionId)(_menuCursor + 1);
}

void OledUi::setFace(FaceExpr expr, uint16_t holdMs) {
  _ovrFace = expr;
  _ovrUntil = millis() + holdMs;
}

void OledUi::setGaze(float gx, float gy, uint16_t holdMs) {
  _gazeTgtX = clampF(gx, -8.0f, 8.0f);
  _gazeTgtY = clampF(gy, -5.0f, 5.0f);
  _gazeHoldUntil = millis() + holdMs;
}

void OledUi::showToast(const char* msg, uint16_t durMs) {
  if (!msg || !msg[0]) return;
  strlcpy(_toastText, msg, sizeof(_toastText));
  _toastActive = true;
  _toastUntil = millis() + durMs;
}

uint8_t OledUi::getWakeSplashPct(unsigned long now) const {
  if (timeReached((uint32_t)now, (uint32_t)_wakeSplashUntil)) return 0;
  unsigned long rem = elapsedMs((uint32_t)_wakeSplashUntil, (uint32_t)now);
  if (rem > WAKE_CLOCK_SPLASH_MS) rem = WAKE_CLOCK_SPLASH_MS;
  return (uint8_t)((rem * 100UL) / WAKE_CLOCK_SPLASH_MS);
}

void OledUi::drawSignalBars(int x, int y, bool connected, int8_t rssi) {
  if (!connected) {
    _disp.drawLine(x, y + 6, x + 6, y, SSD1306_WHITE);
    _disp.drawLine(x, y, x + 6, y + 6, SSD1306_WHITE);
    return;
  }
  int bars = (rssi > -58) ? 4 : (rssi > -68) ? 3 : (rssi > -78) ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int bh = 2 + i * 2;
    if (i < bars) _disp.fillRect(x + i * 3, y + (8 - bh), 2, bh, SSD1306_WHITE);
    else          _disp.drawRect(x + i * 3, y + (8 - bh), 2, bh, SSD1306_WHITE);
  }
}

void OledUi::drawBellIcon(int x, int y) {
  _disp.drawPixel(x + 3, y, SSD1306_WHITE);
  _disp.fillRect(x + 1, y + 1, 5, 4, SSD1306_WHITE);
  _disp.drawFastHLine(x, y + 5, 7, SSD1306_WHITE);
  _disp.drawPixel(x + 3, y + 6, SSD1306_WHITE);
}

void OledUi::drawClockPage(unsigned long now, const ClockSnapshot& clk, const NetSummary& net) {
  int ox = _ox, oy = _oy;
  char dateBuf[16];
  if (clk.timeValid) RtcClock::formatDateShort(clk, dateBuf, sizeof(dateBuf));
  else strlcpy(dateBuf, "TIME NOT SET", sizeof(dateBuf));

  // Header band (y=0..9)
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2 + ox, 1 + oy);
  _disp.print(dateBuf);

  // Clear sync mark + Alarm bell + Wi-Fi bars on right
  if (clk.hasNextAlarm && clk.timeValid) drawBellIcon(86 + ox, 1 + oy);
  _disp.setCursor(97 + ox, 1 + oy);
  if (!clk.timeValid)    _disp.print("!");
  else if (clk.ntpSynced) {
    // Crisp checkmark icon for NTP-synced time
    _disp.drawLine(97 + ox, 5 + oy, 99 + ox, 7 + oy, SSD1306_WHITE);
    _disp.drawLine(99 + ox, 7 + oy, 103 + ox, 2 + oy, SSD1306_WHITE);
  } else {
    _disp.print("~"); // Unsynced / RTC estimate
  }
  drawSignalBars(113 + ox, 1 + oy, net.staConnected, net.rssi);

  // Subtle hairline
  _disp.drawFastHLine(2 + ox, 12 + oy, 124, SSD1306_WHITE);

  // Hero 12-hour clock (y=20..44) — show "--:--" if time not set after power loss
  bool colonOn = ((now / 500UL) % 2) == 0;
  char hm[8];
  if (clk.timeValid) {
    snprintf(hm, sizeof(hm), "%2d%c%02d", clk.hour12, colonOn ? ':' : ' ', clk.minute);
  } else {
    snprintf(hm, sizeof(hm), "--%c--", colonOn ? ':' : ' ');
  }

  _disp.setTextSize(3);
  _disp.setCursor(4 + ox, 20 + oy);
  _disp.print(hm);

  // Right stack: :SS over [AM]/[PM] pill
  _disp.setTextSize(1);
  _disp.setCursor(101 + ox, 20 + oy);
  if (clk.timeValid) _disp.printf(":%02d", clk.second);
  else _disp.print(":--");

  _disp.drawRoundRect(98 + ox, 33 + oy, 26, 11, 2, SSD1306_WHITE);
  _disp.setCursor(105 + ox, 35 + oy);
  _disp.print(clk.timeValid ? (clk.isPm ? "PM" : "AM") : "--");

  // Wake splash progress bar OR clean footer line (y=49..62)
  uint8_t splashPct = getWakeSplashPct(now);
  if (splashPct > 0) {
    _disp.drawRoundRect(8 + ox, 52 + oy, 112, 6, 2, SSD1306_WHITE);
    int fw = (108 * splashPct) / 100;
    if (fw > 0) _disp.fillRect(10 + ox, 54 + oy, fw, 2, SSD1306_WHITE);
  } else {
    _disp.drawFastHLine(2 + ox, 49 + oy, 124, SSD1306_WHITE);
    _disp.setCursor(2 + ox, 54 + oy);
    if (!clk.timeValid) {
      _disp.print(net.staConnected ? "Syncing NTP..." : "Connect WiFi/USB");
    } else if (clk.hasNextAlarm) {
      _disp.printf("AL %d:%02d%s", clk.nextAlarmH12, clk.nextAlarmMin, clk.nextAlarmPm ? "P" : "A");
    } else if (net.staConnected) {
      _disp.print(net.staIp);
    } else if (net.apMode) {
      _disp.print("SETUP AP");
    } else {
      _disp.print("NO WIFI");
    }
    if (clk.swRunning) {
      _disp.setCursor(98 + ox, 54 + oy);
      _disp.print("SW*");
    } else if (clk.cdRunning) {
      _disp.setCursor(98 + ox, 54 + oy);
      _disp.print("CD*");
    }
  }
}

void OledUi::drawFacePage(unsigned long now, const RobotSnapshot& snap) {
  FaceExpr f = _dimmed ? FACE_SLEEPY : _baseFace;
  if (!_dimmed && !timeReached((uint32_t)now, (uint32_t)_ovrUntil)) f = _ovrFace;

  // Auto blink
  if (timeReached((uint32_t)now, (uint32_t)_nextBlink) && f == FACE_NEUTRAL) {
    _blinkUntil = now + 135;
    _nextBlink = now + 2600 + (now % 2800);
  }
  if (!timeReached((uint32_t)now, (uint32_t)_blinkUntil)) f = FACE_BLINK;
  _curFace = f;

  // Gentle curious gaze wander
  if (timeReached((uint32_t)now, (uint32_t)_nextWander) && timeReached((uint32_t)now, (uint32_t)_gazeHoldUntil)) {
    int r = (int)((now / 37) % 6);
    _gazeTgtX = (r == 0) ? -5.0f : (r == 1) ? 5.0f : 0.0f;
    _gazeTgtY = (r == 2) ? -2.0f : (r == 3) ? 2.0f : 0.0f;
    _nextWander = now + 2200 + (now % 1800);
  }
  _gazeX += (_gazeTgtX - _gazeX) * 0.16f;
  _gazeY += (_gazeTgtY - _gazeY) * 0.16f;

  float bob = sinf(now * 0.0028f) * 1.4f;
  int lx = (int)(36 + _gazeX);
  int rx = (int)(92 + _gazeX);
  int cy = (int)(29 + _gazeY + bob);

  if (f == FACE_GIGGLE) {
    // Bouncing squinted > < eyes with happy giggle shake!
    int sx = (int)(sinf(now * 0.045f) * 2.5f);
    int sy = (int)(cosf(now * 0.032f) * 2.0f);
    for (int t = 0; t < 3; t++) {
      _disp.drawLine(lx - 12 + sx, cy - 10 + sy + t, lx + 8 + sx, cy + sy + t, SSD1306_WHITE);
      _disp.drawLine(lx + 8 + sx, cy + sy + t, lx - 12 + sx, cy + 10 + sy + t, SSD1306_WHITE);
      _disp.drawLine(rx + 12 + sx, cy - 10 + sy + t, rx - 8 + sx, cy + sy + t, SSD1306_WHITE);
      _disp.drawLine(rx - 8 + sx, cy + sy + t, rx + 12 + sx, cy + 10 + sy + t, SSD1306_WHITE);
    }
    for (int k = 0; k < 3; k++) {
      _disp.drawLine(lx - 20 + k * 4, cy + 18, lx - 17 + k * 4, cy + 14, SSD1306_WHITE);
      _disp.drawLine(rx + 10 + k * 4, cy + 18, rx + 13 + k * 4, cy + 14, SSD1306_WHITE);
    }
    // Wide giggling open smile (half-circle)
    _disp.fillCircle(64, 48 + sy, 8, SSD1306_WHITE);
    _disp.fillRect(55, 40 + sy, 19, 9, SSD1306_BLACK);
  } else if (f == FACE_LOVE) {
    // Adorable bouncing heart eyes!
    int beat = ((now / 260UL) % 2) ? 1 : 0;
    int r = 8 + beat;
    auto drawHeart = [&](int hx, int hy) {
      _disp.fillCircle(hx - r + 2, hy - 4, r, SSD1306_WHITE);
      _disp.fillCircle(hx + r - 2, hy - 4, r, SSD1306_WHITE);
      _disp.fillTriangle(hx - r * 2 + 2, hy - 1, hx + r * 2 - 2, hy - 1, hx, hy + r * 2, SSD1306_WHITE);
    };
    drawHeart(lx, cy);
    drawHeart(rx, cy);
    _disp.drawCircleHelper(60, 52, 4, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(60, 52, 4, 8, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 52, 4, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 52, 4, 8, SSD1306_WHITE);
  } else if (f == FACE_WINK) {
    // Left eye big & sparkly, right eye playful curved wink!
    _disp.fillRoundRect(lx - 17, cy - 19, 34, 38, 13, SSD1306_WHITE);
    _disp.fillRoundRect(lx - 12, cy - 14, 24, 29, 9, SSD1306_BLACK);
    _disp.fillCircle(lx - 5, cy - 7, 5, SSD1306_WHITE);
    _disp.fillCircle(lx + 5, cy + 6, 2, SSD1306_WHITE);
    for (int t = 0; t < 4; t++) {
      _disp.drawCircleHelper(rx, cy + 8 + t, 15, 1, SSD1306_WHITE);
      _disp.drawCircleHelper(rx, cy + 8 + t, 15, 2, SSD1306_WHITE);
    }
    _disp.drawCircleHelper(60, 52, 4, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(60, 52, 4, 8, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 52, 4, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 52, 4, 8, SSD1306_WHITE);
  } else if (f == FACE_HAPPY) {
    // Big adorable smiling ^ ^ cat eyes
    for (int t = 0; t < 4; t++) {
      _disp.drawCircleHelper(lx, cy + 9 + t, 16, 1, SSD1306_WHITE);
      _disp.drawCircleHelper(lx, cy + 9 + t, 16, 2, SSD1306_WHITE);
      _disp.drawCircleHelper(rx, cy + 9 + t, 16, 1, SSD1306_WHITE);
      _disp.drawCircleHelper(rx, cy + 9 + t, 16, 2, SSD1306_WHITE);
    }
    // Cute blush ticks (///   ///)
    for (int k = 0; k < 3; k++) {
      _disp.drawLine(lx - 20 + k * 4, cy + 16, lx - 17 + k * 4, cy + 12, SSD1306_WHITE);
      _disp.drawLine(rx + 10 + k * 4, cy + 16, rx + 13 + k * 4, cy + 12, SSD1306_WHITE);
    }
    // Happy :3 cat mouth
    _disp.drawCircleHelper(60, 50, 5, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(60, 50, 5, 8, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 50, 5, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(68, 50, 5, 8, SSD1306_WHITE);
    _disp.fillTriangle(62, 47, 66, 47, 64, 50, SSD1306_WHITE);
  } else if (f == FACE_BLINK || f == FACE_SLEEPY) {
    // Soft curved sleepy/blink eyelashes
    for (int t = 0; t < 3; t++) {
      _disp.drawCircleHelper(lx, cy - 3 + t, 14, 4, SSD1306_WHITE);
      _disp.drawCircleHelper(lx, cy - 3 + t, 14, 8, SSD1306_WHITE);
      _disp.drawCircleHelper(rx, cy - 3 + t, 14, 4, SSD1306_WHITE);
      _disp.drawCircleHelper(rx, cy - 3 + t, 14, 8, SSD1306_WHITE);
    }
    // Peaceful tiny mouth
    _disp.drawCircleHelper(61, 51, 3, 4, SSD1306_WHITE);
    _disp.drawCircleHelper(67, 51, 3, 8, SSD1306_WHITE);
  } else {
    // Big adorable anime / cartoon cat eyes with dual sparkle glints!
    float tgtW = (f == FACE_SURPRISED) ? 36.0f : 34.0f;
    float tgtH = (f == FACE_SURPRISED) ? 42.0f : (f == FACE_CURIOUS) ? 39.0f : 38.0f;
    _eyeH += (tgtH - _eyeH) * 0.25f;
    _eyeW += (tgtW - _eyeW) * 0.25f;
    int ew = (int)_eyeW;
    int eh = (int)_eyeH;
    int er = 13;

    _disp.fillRoundRect(lx - ew / 2, cy - eh / 2, ew, eh, er, SSD1306_WHITE);
    _disp.fillRoundRect(rx - ew / 2, cy - eh / 2, ew, eh, er, SSD1306_WHITE);

    // Big cute dark pupil depth + bright dual sparkles inside each eye
    _disp.fillRoundRect(lx - ew / 2 + 5, cy - eh / 2 + 5, ew - 10, eh - 9, 9, SSD1306_BLACK);
    _disp.fillRoundRect(rx - ew / 2 + 5, cy - eh / 2 + 5, ew - 10, eh - 9, 9, SSD1306_BLACK);

    // Large upper-left sparkle (gives unmistakable cartoon/cat shine!)
    _disp.fillCircle(lx - 5 + (int)(_gazeX * 0.35f), cy - 7 + (int)(_gazeY * 0.3f), 5, SSD1306_WHITE);
    _disp.fillCircle(rx - 5 + (int)(_gazeX * 0.35f), cy - 7 + (int)(_gazeY * 0.3f), 5, SSD1306_WHITE);
    // Tiny secondary lower-right sparkle
    _disp.fillCircle(lx + 5 + (int)(_gazeX * 0.25f), cy + 6 + (int)(_gazeY * 0.2f), 2, SSD1306_WHITE);
    _disp.fillCircle(rx + 5 + (int)(_gazeX * 0.25f), cy + 6 + (int)(_gazeY * 0.2f), 2, SSD1306_WHITE);

    // Subtle cute cat nose + mouth (o on curious/surprised, :3 otherwise)
    int ny = 52;
    if (f == FACE_SURPRISED) {
      _disp.drawCircle(64, ny + 1, 4, SSD1306_WHITE);
    } else if (f == FACE_CURIOUS) {
      _disp.drawCircle(64, ny + 1, 2, SSD1306_WHITE);
    } else {
      _disp.fillTriangle(62, ny - 2, 66, ny - 2, 64, ny + 1, SSD1306_WHITE);
      _disp.drawCircleHelper(60, ny + 1, 4, 4, SSD1306_WHITE);
      _disp.drawCircleHelper(60, ny + 1, 4, 8, SSD1306_WHITE);
      _disp.drawCircleHelper(68, ny + 1, 4, 4, SSD1306_WHITE);
      _disp.drawCircleHelper(68, ny + 1, 4, 8, SSD1306_WHITE);
    }
  }

  (void)snap;
}

void OledUi::drawStopwatchPage(const ClockSnapshot& clk) {
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2, 1);
  _disp.print("STOPWATCH");
  _disp.drawRoundRect(92, 0, 34, 10, 2, SSD1306_WHITE);
  _disp.setCursor(98, 2);
  _disp.print(clk.swRunning ? "RUN" : (clk.swElapsedMs > 0 ? "STOP" : "RDY"));
  _disp.drawFastHLine(2, 12, 124, SSD1306_WHITE);

  char buf[16];
  RtcClock::formatStopwatch(clk.swElapsedMs, buf, sizeof(buf));
  int tw = (int)strlen(buf) * 12;
  _disp.setTextSize(2);
  _disp.setCursor((SCREEN_WIDTH - tw) / 2, 22);
  _disp.print(buf);

  _disp.drawFastHLine(2, 46, 124, SSD1306_WHITE);
  _disp.setTextSize(1);
  if (clk.swTotalLaps > 0) {
    char lbuf[16];
    RtcClock::formatStopwatch(clk.swLastLapMs, lbuf, sizeof(lbuf));
    _disp.setCursor(2, 52);
    _disp.printf("LAP %lu", (unsigned long)clk.swTotalLaps);
    _disp.setCursor(74, 52);
    _disp.print(lbuf);
  } else {
    _disp.setCursor(2, 52);
    _disp.print("CH:Go HD:Lap C+H:Rst");
  }
}

void OledUi::drawCountdownPage(const ClockSnapshot& clk) {
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2, 1);
  _disp.print("COUNTDOWN");
  _disp.drawRoundRect(92, 0, 34, 10, 2, SSD1306_WHITE);
  _disp.setCursor(97, 2);
  _disp.print(clk.cdFinished ? "DONE" : (clk.cdRunning ? "RUN" : "SET"));
  _disp.drawFastHLine(2, 12, 124, SSD1306_WHITE);

  char buf[16];
  RtcClock::formatCountdown(clk.cdRemainMs, buf, sizeof(buf));
  int tw = (int)strlen(buf) * 12;
  _disp.setTextSize(2);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor((SCREEN_WIDTH - tw) / 2, 19);
  _disp.print(buf);

  // Clean remaining bar (y=41..47) — zero overlap with text above or below
  _disp.drawRoundRect(8, 41, 112, 7, 2, SSD1306_WHITE);
  if (clk.cdTotalMs > 0) {
    int fw = (int)((108ULL * clk.cdRemainMs) / clk.cdTotalMs);
    if (fw > 0) _disp.fillRect(10, 43, fw, 3, SSD1306_WHITE);
  }

  // Short single-line hint (fits easily inside 128px with ZERO wrap/clip!)
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  const char* hint = clk.cdRunning ? "CH:Stop C+H:Rst" : "CH:Go HD:Set C+H:Rst";
  int hw = (int)strlen(hint) * 6;
  _disp.setCursor((SCREEN_WIDTH - hw) / 2, 54);
  _disp.print(hint);
}

static void formatSpeedCompact(float mbps, char* out, size_t len) {
  if (mbps <= 0.0005f) {
    strlcpy(out, "--", len);
  } else if (mbps < 1.0f) {
    int kbps = (int)lroundf(mbps * 1000.0f);
    if (kbps < 1) kbps = 1;
    snprintf(out, len, "%dK", kbps);
  } else {
    int m = (int)lroundf(mbps);
    snprintf(out, len, "%dM", m);
  }
}

void OledUi::drawNetPage(const NetSummary& net) {
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);

  // Row 1: SSID + signal bars
  _disp.setCursor(2, 2);
  if (net.staConnected) {
    char sbuf[16];
    strlcpy(sbuf, net.ssid, sizeof(sbuf));
    _disp.print(sbuf);
  } else if (net.staConnecting) {
    _disp.print("Connecting...");
  } else if (net.apMode) {
    _disp.print("AP: Noby-Setup");
  } else {
    _disp.print("Wi-Fi Offline");
  }
  drawSignalBars(113, 1, net.staConnected, net.rssi);

  // Row 2: IP address
  _disp.drawFastHLine(2, 14, 124, SSD1306_WHITE);
  _disp.setCursor(2, 19);
  if (net.staConnected) _disp.printf("IP: %s", net.staIp);
  else if (net.apMode)  _disp.printf("IP: %s", net.apIp);
  else                  _disp.print("IP: ---");

  // Row 3: Ping
  _disp.setCursor(2, 35);
  if (!net.staConnected) {
    _disp.print("PING: ---");
  } else if (net.pingOk) {
    _disp.printf("PING: %.0fms  L%u%%", net.lastPingMs, net.lossPct);
  } else {
    _disp.print("PING: WAIT / LOST");
  }

  // Row 4: Crisp vector Down/Up arrows + compact integer value (NO "0.")
  if (net.speedRunning) {
    _disp.setCursor(2, 51);
    _disp.print(net.speedStatus);
  } else {
    char dlBuf[10], ulBuf[10];
    formatSpeedCompact(net.downMbps, dlBuf, sizeof(dlBuf));
    formatSpeedCompact(net.upMbps,   ulBuf, sizeof(ulBuf));
    // Down arrow at (4, 51..58)
    _disp.drawFastVLine(5, 51, 7, SSD1306_WHITE);
    _disp.drawLine(2, 55, 5, 58, SSD1306_WHITE);
    _disp.drawLine(8, 55, 5, 58, SSD1306_WHITE);
    _disp.setCursor(13, 51);
    _disp.print(dlBuf);
    // Up arrow at (68, 51..58)
    _disp.drawFastVLine(69, 51, 7, SSD1306_WHITE);
    _disp.drawLine(66, 54, 69, 51, SSD1306_WHITE);
    _disp.drawLine(72, 54, 69, 51, SSD1306_WHITE);
    _disp.setCursor(77, 51);
    _disp.print(ulBuf);
  }
}

static void formatDaysCompact(uint8_t mask, char out[8]) {
  if (mask == 0x7F) { strlcpy(out, "DAILY", 8); return; }
  if (mask == 0)    { strlcpy(out, "ONCE", 8);  return; }
  if (mask == 0x3E) { strlcpy(out, "WKDY", 8);  return; }
  static const char DCH[7] = { 'S', 'M', 'T', 'W', 'T', 'F', 'S' };
  for (int d = 0; d < 7; d++) out[d] = (mask & (1 << d)) ? DCH[d] : '-';
  out[7] = '\0';
}

void OledUi::drawAlarmsPage(const AlarmItem alarms[MAX_ALARMS]) {
  int ox = _ox, oy = _oy;
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2 + ox, 1 + oy);
  _disp.print("ALARMS (4x12H)");
  _disp.drawFastHLine(2 + ox, 10 + oy, 124, SSD1306_WHITE);

  for (int i = 0; i < MAX_ALARMS; i++) {
    uint8_t h24 = alarms[i].hour24;
    bool pm = (h24 >= 12);
    uint8_t h12 = h24 % 12;
    if (h12 == 0) h12 = 12;
    char dstr[8];
    formatDaysCompact(alarms[i].daysMask, dstr);
    _disp.setCursor(2 + ox, 13 + i * 13 + oy);
    _disp.printf("%c%d %2d:%02d%c %-7s",
                 alarms[i].enabled ? '+' : '-',
                 i + 1, h12, alarms[i].minute, pm ? 'P' : 'A', dstr);
  }
}

void OledUi::drawSetupApPage(const NetSummary& net) {
  int ox = _ox, oy = _oy;
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2 + ox, 1 + oy);
  _disp.print(net.apMode ? "AP READY  CH6" : "AP STARTING...");
  _disp.drawFastHLine(2 + ox, 11 + oy, 124, SSD1306_WHITE);
  char buf[22];
  snprintf(buf, sizeof(buf), "WiFi:%.15s", _cfg ? _cfg->apSsid : DEFAULT_AP_SSID);
  _disp.setCursor(2 + ox, 15 + oy);
  _disp.print(buf);
  snprintf(buf, sizeof(buf), "Pass:%.15s", _cfg ? _cfg->apPass : "");
  _disp.setCursor(2 + ox, 27 + oy);
  _disp.print(buf);
  snprintf(buf, sizeof(buf), "PIN: %s", _cfg ? _cfg->authPin : "------");
  _disp.setCursor(2 + ox, 39 + oy);
  _disp.print(buf);
  snprintf(buf, sizeof(buf), "http://%s", net.apIp[0] ? net.apIp : "192.168.4.1");
  _disp.setCursor(2 + ox, 52 + oy);
  _disp.print(buf);
}

void OledUi::drawAlarmRingPage(unsigned long now, const ClockSnapshot& clk) {
  bool inv = ((now / 320UL) % 2) == 0;
  if (inv) _disp.drawRoundRect(1, 1, 126, 62, 5, SSD1306_WHITE);
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  int lw = (int)strlen(clk.alarmLabel) * 6;
  _disp.setCursor((SCREEN_WIDTH - lw) / 2, 9);
  _disp.print(clk.alarmLabel);

  char tbuf[12];
  snprintf(tbuf, sizeof(tbuf), "%d:%02d %s", clk.hour12, clk.minute, clk.isPm ? "PM" : "AM");
  int tw = (int)strlen(tbuf) * 12;
  _disp.setTextSize(2);
  _disp.setCursor((SCREEN_WIDTH - tw) / 2, 24);
  _disp.print(tbuf);

  _disp.setTextSize(1);
  _disp.setCursor(4, 49);
  _disp.print("TAP:SNOOZE HOLD:STOP");
}

void OledUi::drawMenuPage() {
  const int count = MA_COUNT - 1;
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor(2, 1);
  _disp.print("MENU");
  _disp.setCursor(62, 1);
  _disp.print("L-Hold:Back");
  _disp.drawFastHLine(2, 11, 124, SSD1306_WHITE);

  int start = (int)_menuCursor - 1;
  if (start < 0) start = 0;
  if (start > count - 3) start = count - 3;

  for (int row = 0; row < 3; row++) {
    int idx = start + row;
    int y = 15 + row * 16;
    if (idx == _menuCursor) {
      _disp.fillRoundRect(2, y, 124, 14, 3, SSD1306_WHITE);
      _disp.setTextColor(SSD1306_BLACK);
      _disp.setCursor(8, y + 3);
      _disp.print("> ");
      _disp.print(MENU_LABELS[idx]);
      _disp.setTextColor(SSD1306_WHITE);
    } else {
      _disp.setCursor(14, y + 3);
      _disp.print(MENU_LABELS[idx]);
    }
  }
}

void OledUi::drawChordBar(const RobotSnapshot& snap) {
  if (!snap.chordActive) return;
  _disp.fillRect(10, 0, 108, 12, SSD1306_BLACK);
  _disp.drawRoundRect(10, 0, 108, 11, 2, SSD1306_WHITE);
  int tw = (int)strlen(snap.chordHint) * 6;
  _disp.setTextSize(1);
  _disp.setTextColor(SSD1306_WHITE);
  _disp.setCursor((SCREEN_WIDTH - tw) / 2, 2);
  _disp.print(snap.chordHint);
  _disp.fillRect(0, 62, (SCREEN_WIDTH * snap.chordPct) / 100, 2, SSD1306_WHITE);
}

void OledUi::drawToast(unsigned long now) {
  if (!_toastActive) return;
  if (timeReached((uint32_t)now, (uint32_t)_toastUntil)) {
    _toastActive = false;
    return;
  }
  // Full-screen clean replacement card (NEVER overlays the eyes!)
  _disp.clearDisplay();
  _disp.drawRoundRect(3, 5, 122, 54, 6, SSD1306_WHITE);
  _disp.setTextColor(SSD1306_WHITE);

  size_t len = strlen(_toastText);
  if (len <= 9) {
    // Big crisp size-2 text centered cleanly (readable from 60 cm!)
    _disp.setTextSize(2);
    int tw = (int)len * 12;
    _disp.setCursor((SCREEN_WIDTH - tw) / 2, 24);
    _disp.print(_toastText);
  } else {
    // Clean size-1 centered text with comfortable margin
    _disp.setTextSize(1);
    int tw = (int)len * 6;
    if (tw <= 112) {
      _disp.setCursor((SCREEN_WIDTH - tw) / 2, 28);
      _disp.print(_toastText);
    } else {
      // Split cleanly onto 2 centered lines near space
      char l1[24] = {0}, l2[24] = {0};
      const char* sp = strrchr(_toastText, ' ');
      if (sp && (sp - _toastText) < 18) {
        size_t n1 = sp - _toastText;
        memcpy(l1, _toastText, n1); l1[n1] = '\0';
        strlcpy(l2, sp + 1, sizeof(l2));
      } else {
        memcpy(l1, _toastText, 12); l1[12] = '\0';
        strlcpy(l2, _toastText + 12, sizeof(l2));
      }
      _disp.setCursor((SCREEN_WIDTH - (int)strlen(l1) * 6) / 2, 22);
      _disp.print(l1);
      _disp.setCursor((SCREEN_WIDTH - (int)strlen(l2) * 6) / 2, 35);
      _disp.print(l2);
    }
  }
}

void OledUi::tick(unsigned long now, const RobotSnapshot& snap, const NetSummary& net, const AlarmItem alarms[MAX_ALARMS]) {
  if (!_ok || _off) return;
  if (_cfg && !_dimmed) applyContrast(_cfg->oledContrast);

  // If toast is active (and not ringing an alarm or showing a chord bar), replace the whole screen
  if (_page != PAGE_ALARM_RING && _toastActive && !snap.chordActive) {
    if (!timeReached((uint32_t)now, (uint32_t)_toastUntil)) {
      drawToast(now);
      flushIfDirty();
      return;
    } else {
      _toastActive = false;
    }
  }

  _ox = (int)((now / 30000UL) % 3) - 1;
  _oy = (int)((now / 90000UL) % 3) - 1;

  _disp.clearDisplay();
  switch (_page) {
    case PAGE_CLOCK:      drawClockPage(now, snap.clk, net); break;
    case PAGE_FACE:       drawFacePage(now, snap); break;
    case PAGE_STOPWATCH:  drawStopwatchPage(snap.clk); break;
    case PAGE_COUNTDOWN:  drawCountdownPage(snap.clk); break;
    case PAGE_NET:        drawNetPage(net); break;
    case PAGE_ALARMS:     drawAlarmsPage(alarms); break;
    case PAGE_SETUP_AP:   drawSetupApPage(net); break;
    case PAGE_ALARM_RING: drawAlarmRingPage(now, snap.clk); break;
    case PAGE_MENU:       drawMenuPage(); break;
    default:              drawFacePage(now, snap); break;
  }
  if (_page != PAGE_ALARM_RING) {
    drawChordBar(snap);
  }
  flushIfDirty();

  _frames++;
  if (elapsedMs((uint32_t)now, (uint32_t)_fpsWinMs) >= 1000UL) {
    _fps = _frames;
    _frames = 0;
    _fpsWinMs = now;
  }
}
