#include "oled_ui.h"
#include <Wire.h>
#include <math.h>
#include <string.h>

OledUi oledUi;

static portMUX_TYPE gOledMacroMux = portMUX_INITIALIZER_UNLOCKED;
static const uint8_t MENU_ITEM_COUNT = 8;

bool OledUi::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(I2C_FAST_CLOCK_HZ);

  _ok = _disp.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR);
  if (!_ok) {
    Serial.println("[OLED] SSD1306 init failed at 0x3C!");
    return false;
  }
  _disp.cp437(true);
  _disp.setTextWrap(false);
  setContrast(0xCF);
  _curRig = targetRigForExpr(FACE_AWAKE);
  _nextAutoBlink = millis() + 2500;
  _nextWander    = millis() + 1800;
  _fpsWindowMs   = millis();
  Serial.println("[OLED] SSD1306 OK @ 400kHz I2C");
  return true;
}

void OledUi::setContrast(uint8_t val) {
  if (!_ok) return;
  _disp.ssd1306_command(SSD1306_SETCONTRAST);
  _disp.ssd1306_command(val);
}

void OledUi::wake() {
  if (!_ok) return;
  if (_displayOff) {
    _disp.ssd1306_command(SSD1306_DISPLAYON);
    _displayOff = false;
  }
  if (_dimmed) {
    setContrast(0xCF);
    _dimmed = false;
  }
}

void OledUi::setDimmed(bool dim) {
  if (!_ok || _displayOff || _dimmed == dim) return;
  _dimmed = dim;
  setContrast(dim ? 0x05 : 0xCF);
}

void OledUi::setDisplayOff(bool off) {
  if (!_ok || _displayOff == off) return;
  _displayOff = off;
  _disp.ssd1306_command(off ? SSD1306_DISPLAYOFF : SSD1306_DISPLAYON);
  if (!off) {
    _dimmed = false;
    setContrast(0xCF);
  }
}

void OledUi::showBootScreen(const char* line1, const char* line2) {
  if (!_ok) return;
  wake();
  _disp.clearDisplay();
  _disp.drawRoundRect(0, 0, 128, 64, 5, WHITE);
  _disp.setTextColor(WHITE);
  _disp.setTextSize(2);
  _disp.setCursor(14, 8);
  _disp.print("NOBY v2");
  _disp.drawLine(8, 28, 120, 28, WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(8, 35);
  _disp.print(line1 ? line1 : "");
  _disp.setCursor(8, 47);
  _disp.print(line2 ? line2 : "");
  _disp.display();
}

void OledUi::setFace(FaceExpr expr, uint16_t holdMs) {
  _ovrExpr  = expr;
  _ovrUntil = millis() + holdMs;
}

void OledUi::triggerBlink(uint16_t ms) {
  _blinkUntil = millis() + ms;
}

void OledUi::setGazeTarget(float gx, float gy, uint16_t holdMs) {
  _gazeTgtX = clampF(gx, -1.0f, 1.0f);
  _gazeTgtY = clampF(gy, -1.0f, 1.0f);
  if (holdMs > 0) _gazeHoldUntil = millis() + holdMs;
}

void OledUi::say(const char* text, uint16_t durMs, FaceExpr withExpr) {
  if (!text || !text[0]) return;
  strlcpy(_textBuf, text, sizeof(_textBuf));
  _textActive = true;
  _textUntil  = millis() + max((uint16_t)700, durMs);
  if (withExpr < FACE_COUNT) {
    setFace(withExpr, durMs);
  }
}

void OledUi::clearText() {
  _textActive = false;
  _textBuf[0] = '\0';
}

void OledUi::setPage(OledPage p) {
  _page = (p < PAGE_COUNT) ? p : PAGE_FACE;
  _menuActive = (_page == PAGE_MENU);
}

void OledUi::enterMenu() {
  _menuActive = true;
  _page = PAGE_MENU;
}

void OledUi::exitMenu() {
  _menuActive = false;
  _page = PAGE_FACE;
}

void OledUi::setMacroNames(const String names[], int count) {
  portENTER_CRITICAL(&gOledMacroMux);
  _macroCount = (uint8_t)clampI(count, 0, 8);
  for (uint8_t i = 0; i < _macroCount; i++) {
    strlcpy(_macroNames[i], names[i].c_str(), sizeof(_macroNames[i]));
  }
  if (_macroPickIdx >= _macroCount) _macroPickIdx = 0;
  portEXIT_CRITICAL(&gOledMacroMux);
}

bool OledUi::handleTouchForUi(const TouchGesture& g, MenuActionId& outAction, char* outArg, size_t argLen) {
  outAction = MA_NONE;
  if (outArg && argLen) outArg[0] = '\0';

  // Triple-tap plate 3 (D4) or hug chord toggles On-Robot Menu / Pages
  if (g.type == TG_TRIPLE_TAP && g.plate == 3) {
    if (_menuActive || _page != PAGE_FACE) exitMenu();
    else enterMenu();
    return true;
  }

  if (!_menuActive && _page == PAGE_FACE) {
    return false; // Normal companion/game touch handling
  }

  // On-robot navigation when viewing Menu or Info Pages (Net / Brain / IO):
  // Plate 1 (D33) = Up / Prev, Plate 2 (D32) = Down / Next, Plate 0 (D15) = Select, Plate 3 (D4) = Back/Exit
  if (g.type == TG_TAP || g.type == TG_DOUBLE_TAP) {
    if (_page != PAGE_MENU) {
      if (g.plate == 1) _page = (OledPage)((_page + PAGE_COUNT - 1) % PAGE_COUNT);
      else if (g.plate == 2) _page = (OledPage)((_page + 1) % PAGE_COUNT);
      else if (g.plate == 0) enterMenu();
      else if (g.plate == 3) exitMenu();
      _menuActive = (_page == PAGE_MENU);
      return true;
    }

    // In PAGE_MENU
    if (g.plate == 1) {
      _menuCursor = (_menuCursor + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
      return true;
    }
    if (g.plate == 2) {
      _menuCursor = (_menuCursor + 1) % MENU_ITEM_COUNT;
      return true;
    }
    if (g.plate == 3) {
      exitMenu();
      return true;
    }
    if (g.plate == 0) {
      switch (_menuCursor) {
        case 0: outAction = MA_NEXT_MODE; break;
        case 1: _page = PAGE_NET;   _menuActive = false; break;
        case 2: _page = PAGE_BRAIN; _menuActive = false; break;
        case 3: _page = PAGE_IO;    _menuActive = false; break;
        case 4:
          portENTER_CRITICAL(&gOledMacroMux);
          if (_macroCount > 0) {
            outAction = MA_RUN_MACRO;
            if (outArg) strlcpy(outArg, _macroNames[_macroPickIdx], argLen);
            _macroPickIdx = (_macroPickIdx + 1) % _macroCount;
          }
          portEXIT_CRITICAL(&gOledMacroMux);
          if (outAction == MA_RUN_MACRO) exitMenu();
          break;
        case 5: outAction = MA_TOGGLE_HUD; break;
        case 6: outAction = MA_TOGGLE_SOUND; break;
        case 7: outAction = MA_CALIBRATE_TOUCH; exitMenu(); break;
      }
      return true;
    }
  }
  return true; // swallow presses while inside UI menu
}

OledUi::EyeRig OledUi::targetRigForExpr(FaceExpr e) const {
  EyeRig r = { 40, 28, 11, 0, 0, 0, 7, _gazeX, _gazeY };
  switch (e) {
    case FACE_BLINK:      r.h = 4;  r.r = 2; r.pupilR = 0; break;
    case FACE_SLEEPY:     r.h = 13; r.r = 5; r.lidTop = 4; r.pupilR = 4; break;
    case FACE_DREAMING:   r.h = 5;  r.r = 2; r.pupilR = 0; break;
    case FACE_ANGRY:      r.h = 22; r.r = 7; r.slant = 8;  r.pupilR = 6; break;
    case FACE_ALERT:      r.h = 26; r.r = 7; r.slant = 7;  r.pupilR = 5; break;
    case FACE_SAD:        r.h = 24; r.r = 9; r.slant = -7; r.pupilR = 6; break;
    case FACE_SURPRISED:  r.w = 40; r.h = 34; r.r = 17; r.pupilR = 4; break;
    case FACE_SCARED:     r.w = 38; r.h = 34; r.r = 17; r.pupilR = 3; break;
    case FACE_EXCITED:    r.w = 42; r.h = 32; r.r = 15; r.pupilR = 8; break;
    case FACE_CUTE:       r.w = 40; r.h = 30; r.r = 15; r.pupilR = 9; break;
    case FACE_SUSPICIOUS: r.h = 15; r.r = 6; r.lidTop = 3; r.pupilR = 5; break;
    case FACE_POUT:       r.h = 20; r.r = 8; r.lidTop = 2; r.pupilR = 6; break;
    case FACE_AWAKE:      r.w = 40; r.h = 32; r.r = 15; r.pupilR = 7; break;
    default: break;
  }
  return r;
}

FaceExpr OledUi::resolveExpr(unsigned long now, const RobotSnapshot& snap) {
  if (snap.sleeping) {
    return snap.dreaming ? FACE_DREAMING : FACE_SLEEPY;
  }
  if (now < _blinkUntil) return FACE_BLINK;
  if (now < _ovrUntil)   return _ovrExpr;

  if (now >= _nextAutoBlink) {
    _nextAutoBlink = now + 3000UL + random(0, 2600);
    _blinkUntil = now + 130;
    return FACE_BLINK;
  }

  switch (snap.mood) {
    case MOOD_EUPHORIC:  return FACE_EXCITED;
    case MOOD_HAPPY:     return FACE_HAPPY;
    case MOOD_PLAYFUL:   return FACE_CUTE;
    case MOOD_CURIOUS:   return FACE_AWAKE;
    case MOOD_CONTENT:   return FACE_HAPPY;
    case MOOD_BORED:     return FACE_POUT;
    case MOOD_LONELY:    return FACE_SAD;
    case MOOD_ANXIOUS:   return FACE_SUSPICIOUS;
    case MOOD_JEALOUS:   return FACE_POUT;
    case MOOD_ANGRY:     return FACE_ANGRY;
    case MOOD_SCARED:    return FACE_SCARED;
    case MOOD_SAD:       return FACE_SAD;
    case MOOD_SLEEPY:    return FACE_SLEEPY;
    case MOOD_DREAMING:  return FACE_DREAMING;
    case MOOD_SURPRISED: return FACE_SURPRISED;
    default:             return FACE_NEUTRAL;
  }
}

void OledUi::drawBar(int x, int y, int w, int h, int pct) {
  pct = clampI(pct, 0, 100);
  _disp.drawRect(x, y, w, h, WHITE);
  int fw = ((w - 2) * pct) / 100;
  if (fw > 0) _disp.fillRect(x + 1, y + 1, fw, h - 2, WHITE);
}

void OledUi::drawTopHud(const RobotSnapshot& snap, const NetSummary& net) {
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(1, 0);
  _disp.print(modeToShort(snap.mode));
  _disp.print(" ");
  // Truncate mood nicely to 8 chars max
  char mbuf[10];
  strlcpy(mbuf, moodToName(snap.mood), sizeof(mbuf));
  _disp.print(mbuf);

  // Right side: Net + Energy battery
  _disp.setCursor(82, 0);
  if (net.wsClients > 0) _disp.printf("W%u", net.wsClients);
  else if (net.staConnected) _disp.print("ST");
  else _disp.print("AP");

  // Mini battery/energy icon (16x7)
  int ex = 104;
  _disp.drawRect(ex, 1, 20, 6, WHITE);
  _disp.fillRect(ex + 20, 2, 2, 4, WHITE);
  int fill = clampI((int)(snap.energy * 18.0f), 0, 18);
  if (fill > 0) _disp.fillRect(ex + 1, 2, fill, 4, WHITE);

  _disp.drawLine(0, 9, 127, 9, WHITE);
}

void OledUi::drawSpeechBar(const char* text) {
  _disp.fillRoundRect(1, 49, 126, 15, 3, BLACK);
  _disp.drawRoundRect(1, 49, 126, 15, 3, WHITE);
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);

  char line[21];
  strlcpy(line, text, sizeof(line));
  int len = strlen(line);
  int x = (128 - len * 6) / 2;
  if (x < 4) x = 4;
  _disp.setCursor(x, 53);
  _disp.print(line);
}

void OledUi::drawMultiLineNote(FaceExpr expr, const char* text) {
  _disp.drawRoundRect(2, 12, 124, 50, 4, WHITE);
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(7, 15);
  _disp.print(faceToName(expr));
  _disp.drawLine(5, 24, 122, 24, WHITE);

  // Word-wrap up to 4 lines of 19 chars
  int y = 27;
  const char* p = text;
  for (int row = 0; row < 4 && *p; row++) {
    char buf[20];
    int n = 0;
    int lastSp = -1;
    while (p[n] && n < 19) {
      if (p[n] == '\n') { lastSp = n; break; }
      if (p[n] == ' ') lastSp = n;
      buf[n] = p[n];
      n++;
    }
    if (p[n] && p[n] != '\n' && lastSp > 6) {
      n = lastSp;
    }
    memcpy(buf, p, n);
    buf[n] = '\0';
    _disp.setCursor(7, y);
    _disp.print(buf);
    y += 9;
    p += n;
    while (*p == ' ' || *p == '\n') p++;
  }
}

void OledUi::drawFaceView(FaceExpr expr, const RobotSnapshot& snap, bool compactForSpeech) {
  bool hud = _cfg && _cfg->hudEnabled;
  int topY = hud ? 11 : 2;
  int botY = compactForSpeech ? 48 : 62;
  int cy   = (topY + botY) / 2;
  float vScale = (float)(botY - topY) / 56.0f;
  vScale = clampF(vScale, 0.58f, 1.0f);

  float breath = sinf(_breathPhase) * 1.4f;
  float wobX   = sinf((float)millis() * 0.004f) * 1.2f;
  int shakeX   = (expr == FACE_SCARED || expr == FACE_ANGRY || expr == FACE_ALERT)
                   ? (int)(sinf((float)millis() * 0.04f) * (expr == FACE_SCARED ? 3.0f : 1.5f))
                   : 0;

  int ew = (int)_curRig.w;
  int eh = max(3, (int)(_curRig.h * vScale + breath * 0.6f));
  int er = min((int)_curRig.r, min(ew, eh) / 2);

  int lx = 33 + (int)wobX + shakeX - ew / 2;
  int rx = 95 + (int)wobX + shakeX - ew / 2;
  int ey = cy - eh / 2 + (int)(breath * 0.4f);

  // Special full custom eyes (Happy arcs / Love hearts / Cool shades / Wink)
  if (expr == FACE_HAPPY) {
    int arcH = max(6, (int)(12 * vScale));
    for (int t = 0; t < 3; t++) {
      for (int i = 0; i < 26; i++) {
        float a = (float)i / 25.0f * 3.1416f;
        int dy = (int)(sinf(a) * arcH);
        _disp.drawPixel(20 + (int)wobX + i, cy + 4 - dy + t, WHITE);
        _disp.drawPixel(82 + (int)wobX + i, cy + 4 - dy + t, WHITE);
      }
    }
    _disp.fillCircle(17 + (int)wobX, cy + 9, 3, WHITE);
    _disp.fillCircle(111 + (int)wobX, cy + 9, 3, WHITE);
    return;
  }

  if (expr == FACE_LOVE) {
    int pulse = (int)(sinf((float)millis() * 0.006f) * 2.0f);
    auto heart = [&](int hx, int hy) {
      int rad = max(5, (int)(7 * vScale) + pulse / 2);
      _disp.fillCircle(hx - rad + 2, hy - 2, rad, WHITE);
      _disp.fillCircle(hx + rad - 2, hy - 2, rad, WHITE);
      _disp.fillTriangle(hx - rad * 2 + 2, hy, hx + rad * 2 - 2, hy, hx, hy + rad * 2 + 1, WHITE);
    };
    heart(33 + (int)wobX, cy);
    heart(95 + (int)wobX, cy);
    return;
  }

  if (expr == FACE_COOL) {
    int shH = max(14, (int)(22 * vScale));
    int sy  = cy - shH / 2;
    _disp.fillRoundRect(10 + (int)wobX, sy, 48, shH, 6, WHITE);
    _disp.fillRoundRect(70 + (int)wobX, sy, 48, shH, 6, WHITE);
    _disp.fillRect(56 + (int)wobX, sy + 5, 16, 4, WHITE);
    _disp.drawLine(18 + (int)wobX, sy + 4, 28 + (int)wobX, sy + shH - 4, BLACK);
    _disp.drawLine(78 + (int)wobX, sy + 4, 88 + (int)wobX, sy + shH - 4, BLACK);
    return;
  }

  // Left eye
  _disp.fillRoundRect(lx, ey, ew, eh, er, WHITE);

  // Right eye (or wink arc)
  if (expr == FACE_WINK) {
    int arcH = max(5, (int)(10 * vScale));
    for (int t = 0; t < 3; t++) {
      for (int i = 0; i < 24; i++) {
        float a = (float)i / 23.0f * 3.1416f;
        _disp.drawPixel(83 + (int)wobX + i, cy + 4 - (int)(sinf(a) * arcH) + t, WHITE);
      }
    }
  } else {
    _disp.fillRoundRect(rx, ey, ew, eh, er, WHITE);
  }

  // Pupils when eyes open
  int pr = (int)(_curRig.pupilR * vScale);
  if (eh >= 10 && pr >= 2) {
    int pox = (int)(_curRig.lookX * 6.0f);
    int poy = (int)(_curRig.lookY * 4.0f * vScale);
    auto pupil = [&](int px, int py) {
      _disp.fillCircle(px, py, pr, BLACK);
      _disp.fillCircle(px - pr / 3, py - pr / 3, max(1, pr / 3), WHITE);
    };
    pupil(33 + (int)wobX + shakeX + pox, cy + poy);
    if (expr != FACE_WINK) {
      pupil(95 + (int)wobX + shakeX + pox, cy + poy);
    }
  }

  // Eyelid slant cutouts (angry / sad)
  int sl = (int)(_curRig.slant * vScale);
  if (sl > 1) {
    _disp.fillTriangle(lx - 1, ey - 1, lx + ew + 1, ey - 1, lx + ew + 1, ey + sl, BLACK);
    _disp.fillTriangle(rx - 1, ey - 1, rx + ew + 1, ey - 1, rx - 1, ey + sl, BLACK);
  } else if (sl < -1) {
    int s = -sl;
    _disp.fillTriangle(lx - 1, ey - 1, lx + ew + 1, ey - 1, lx - 1, ey + s, BLACK);
    _disp.fillTriangle(rx - 1, ey - 1, rx + ew + 1, ey - 1, rx + ew + 1, ey + s, BLACK);
  }

  // Overlays (Zzz, Dream, Tears, Mouths, Alert!)
  if (expr == FACE_SLEEPY) {
    int zy = topY + 2 + (int)(sinf((float)millis() * 0.004f) * 3.0f);
    _disp.setTextColor(WHITE);
    _disp.setTextSize(1);
    _disp.setCursor(112, zy);
    _disp.print("zZ");
  } else if (expr == FACE_DREAMING) {
    int bb = (int)(sinf((float)millis() * 0.004f) * 3.0f);
    _disp.drawCircle(112, topY + 7 + bb, 4, WHITE);
    _disp.drawCircle(104, topY + 13 + bb / 2, 2, WHITE);
  } else if (expr == FACE_SAD) {
    int ty = ey + eh + 2 + ((millis() / 120) % 4);
    if (ty < botY - 2) _disp.fillCircle(42 + (int)wobX, ty, 2, WHITE);
  } else if (expr == FACE_SURPRISED && !compactForSpeech) {
    _disp.fillCircle(64, botY - 6, 4, WHITE);
    _disp.fillCircle(64, botY - 6, 2, BLACK);
  } else if (expr == FACE_POUT && !compactForSpeech) {
    _disp.fillRoundRect(56, botY - 7, 16, 3, 1, WHITE);
  } else if (expr == FACE_ALERT) {
    _disp.setTextColor(WHITE);
    _disp.setTextSize(2);
    _disp.setCursor(59, topY + 2);
    _disp.print("!");
  }
}

void OledUi::drawNetPage(const RobotSnapshot& snap, const NetSummary& net) {
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(0, 0);
  _disp.printf("NET & SYS  [%s]", modeToShort(snap.mode));
  _disp.drawLine(0, 9, 127, 9, WHITE);

  _disp.setCursor(0, 12);
  _disp.printf("AP : %s", _cfg ? _cfg->apSsid : "Noby");
  _disp.setCursor(0, 21);
  _disp.printf("IP : %s", net.apIp[0] ? net.apIp : "192.168.4.1");
  _disp.setCursor(0, 30);
  if (net.staConnected) _disp.printf("STA: %s", net.staIp);
  else _disp.print("STA: (not joined)");
  _disp.setCursor(0, 39);
  _disp.printf("AI : %s", net.groqBusy ? "Thinking..." : (net.groqReady ? net.groqStatus : "Offline (no STA)"));
  _disp.setCursor(0, 48);
  _disp.printf("WS:%u Heap:%uK %uFPS", net.wsClients, (unsigned)(snap.freeHeap / 1024), snap.oledFps);
  _disp.setCursor(0, 56);
  _disp.print("T1/2:Page T0:Menu T3:X");
}

void OledUi::drawBrainPage(const RobotSnapshot& snap) {
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(0, 0);
  _disp.printf("MIND: %s", moodToName(snap.mood));
  _disp.drawLine(0, 9, 127, 9, WHITE);

  struct Row { const char* lbl; float val; };
  Row rows[4] = {
    { "HAP", snap.happiness },
    { "CUR", snap.curiosity },
    { "ENG", snap.energy },
    { "AFF", snap.affection }
  };
  Row rows2[4] = {
    { "ANG", snap.anger },
    { "FER", snap.fear },
    { "BOR", snap.boredom },
    { "LON", snap.loneliness }
  };

  for (int i = 0; i < 4; i++) {
    int y = 12 + i * 9;
    _disp.setCursor(0, y);
    _disp.print(rows[i].lbl);
    drawBar(20, y + 1, 40, 6, (int)(rows[i].val * 100));

    _disp.setCursor(65, y);
    _disp.print(rows2[i].lbl);
    drawBar(85, y + 1, 40, 6, (int)(rows2[i].val * 100));
  }

  _disp.setCursor(0, 48);
  _disp.printf("Step:%lu  Int:%lu", (unsigned long)snap.trainSteps, (unsigned long)snap.lifetimeInteractions);
  _disp.setCursor(0, 56);
  _disp.printf("Act:%s  Hi:%u",
               snap.lastAction >= 0 ? actionToName((AutoActionId)snap.lastAction) : "-",
               snap.gameHighScore);
}

void OledUi::drawIoPage(const RobotSnapshot& snap) {
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(0, 0);
  _disp.printf("I/O  IMU:%s", snap.imuPresent ? "OK" : "NO");
  _disp.drawLine(0, 9, 127, 9, WHITE);

  static const uint8_t pins[4] = { 15, 33, 32, 4 };
  for (int i = 0; i < 4; i++) {
    int y = 12 + i * 9;
    _disp.setCursor(0, y);
    _disp.printf("T%d(%2u)%c%4u", i, pins[i], snap.touchActive[i] ? '*' : ':', snap.touchRaw[i]);
    drawBar(78, y + 1, 48, 6, snap.touchIntensity[i]);
  }

  _disp.setCursor(0, 48);
  _disp.printf("A:%+4d/%3u B:%+4d/%3u", snap.leftCmd, snap.leftPwm, snap.rightCmd, snap.rightPwm);
  _disp.setCursor(0, 56);
  _disp.printf("D2:%3u D12:%3u Bz:%s", snap.ledD2Duty, snap.ledD12Duty,
               (_cfg && _cfg->buzzerEnabled) ? "ON" : "OFF");
}

void OledUi::drawMenuPage(const RobotSnapshot& snap) {
  _disp.setTextColor(WHITE);
  _disp.setTextSize(1);
  _disp.setCursor(0, 0);
  _disp.print("MENU [T1/2:Mv T0:Go]");
  _disp.drawLine(0, 9, 127, 9, WHITE);

  char labels[MENU_ITEM_COUNT][22];
  snprintf(labels[0], 22, "Mode: %s", modeToName(snap.mode));
  snprintf(labels[1], 22, "View: Network & Sys");
  snprintf(labels[2], 22, "View: Mind & RL");
  snprintf(labels[3], 22, "View: Touch & Motor");
  char macLbl[24] = "(none)";
  portENTER_CRITICAL(&gOledMacroMux);
  if (_macroCount > 0) strlcpy(macLbl, _macroNames[_macroPickIdx], sizeof(macLbl));
  portEXIT_CRITICAL(&gOledMacroMux);
  snprintf(labels[4], 22, "Run: %.16s", macLbl);
  snprintf(labels[5], 22, "OLED HUD: %s", (_cfg && _cfg->hudEnabled) ? "ON" : "OFF");
  snprintf(labels[6], 22, "Sound: %s", (_cfg && _cfg->buzzerEnabled) ? "ON" : "OFF");
  snprintf(labels[7], 22, "Calibrate Touch");

  // Show 5 visible lines around cursor
  int start = clampI((int)_menuCursor - 2, 0, MENU_ITEM_COUNT - 5);
  for (int row = 0; row < 5; row++) {
    int idx = start + row;
    int y = 12 + row * 10;
    if (idx == _menuCursor) {
      _disp.fillRect(0, y - 1, 128, 9, WHITE);
      _disp.setTextColor(BLACK);
    } else {
      _disp.setTextColor(WHITE);
    }
    _disp.setCursor(3, y);
    _disp.print(labels[idx]);
  }
  _disp.setTextColor(WHITE);
}

void OledUi::tick35ms(unsigned long now, const RobotSnapshot& snap, const NetSummary& net) {
  if (!_ok || _displayOff) return;

  _breathPhase += 0.08f;

  // Eye wander when gaze not held
  if (now >= _gazeHoldUntil && now >= _nextWander) {
    _gazeTgtX = (float)random(-100, 101) / 100.0f;
    _gazeTgtY = (float)random(-70,  71)  / 100.0f;
    _nextWander = now + 1600UL + random(0, 2600);
  }
  _gazeX += (_gazeTgtX - _gazeX) * 0.14f;
  _gazeY += (_gazeTgtY - _gazeY) * 0.14f;

  if (_textActive && now >= _textUntil) {
    _textActive = false;
  }

  FaceExpr expr = resolveExpr(now, snap);
  _curShownExpr = expr;
  EyeRig tgt    = targetRigForExpr(expr);
  const float alpha = 0.30f;
  _curRig.w      += (tgt.w      - _curRig.w)      * alpha;
  _curRig.h      += (tgt.h      - _curRig.h)      * alpha;
  _curRig.r      += (tgt.r      - _curRig.r)      * alpha;
  _curRig.lidTop += (tgt.lidTop - _curRig.lidTop) * alpha;
  _curRig.lidBot += (tgt.lidBot - _curRig.lidBot) * alpha;
  _curRig.slant  += (tgt.slant  - _curRig.slant)  * alpha;
  _curRig.pupilR += (tgt.pupilR - _curRig.pupilR) * alpha;
  _curRig.lookX   = _gazeX;
  _curRig.lookY   = _gazeY;

  _disp.clearDisplay();

  switch (_page) {
    case PAGE_NET:   drawNetPage(snap, net);   break;
    case PAGE_BRAIN: drawBrainPage(snap);      break;
    case PAGE_IO:    drawIoPage(snap);         break;
    case PAGE_MENU:  drawMenuPage(snap);       break;
    case PAGE_FACE:
    default: {
      if (_cfg && _cfg->hudEnabled) drawTopHud(snap, net);
      if (_textActive && strlen(_textBuf) > 19) {
        drawMultiLineNote(expr, _textBuf);
      } else {
        drawFaceView(expr, snap, _textActive);
        if (_textActive) drawSpeechBar(_textBuf);
      }
      break;
    }
  }

  _disp.display();

  // FPS measurement
  _frameCounter++;
  if (now - _fpsWindowMs >= 1000UL) {
    _fps = _frameCounter;
    _frameCounter = 0;
    _fpsWindowMs  = now;
  }
}
