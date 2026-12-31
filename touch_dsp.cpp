#include "touch_dsp.h"
#include <esp_sleep.h>
#include <string.h>

TouchDsp touchDsp;

void TouchDsp::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  memset(_hist, 0, sizeof(_hist));
  memset(_active, 0, sizeof(_active));
  memset(_candState, 0, sizeof(_candState));
  memset(_candCount, 0, sizeof(_candCount));
  memset(_pressStart, 0, sizeof(_pressStart));
  memset(_holdBackSent, 0, sizeof(_holdBackSent));
  memset(_tapCount, 0, sizeof(_tapCount));
  memset(_tapDeadline, 0, sizeof(_tapDeadline));

  // Take initial baseline quickly (fast boot for 5s clock splash)
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint32_t sum = 0;
    for (int r = 0; r < 6; r++) {
      uint16_t v = touchRead(TOUCH_PINS[i]);
      sum += v;
      _hist[i][r % 3] = v;
    }
    uint16_t avg = (uint16_t)(sum / 6);
    _rawFilt[i] = avg;
    _baseline[i] = clampF((float)avg, 12.0f, 5000.0f);
  }
  _calActive = false;
}

void TouchDsp::startCalibration() {
  _calActive = true;
  _calStep = 0;
  memset(_calSum, 0, sizeof(_calSum));
  memset(_active, 0, sizeof(_active));
  memset(_tapCount, 0, sizeof(_tapCount));
}

uint16_t TouchDsp::median3(uint16_t a, uint16_t b, uint16_t c) const {
  if (a > b) { uint16_t t = a; a = b; b = t; }
  if (b > c) { uint16_t t = b; b = c; c = t; }
  if (a > b) { uint16_t t = a; a = b; b = t; }
  return b;
}

uint16_t TouchDsp::getPressThr(uint8_t i) const {
  uint8_t sens = _cfg ? clampI(_cfg->touchSensPct, 50, 94) : TOUCH_DEFAULT_SENS;
  int byPct = (int)(_baseline[i] * (float)sens / 100.0f);
  int byAbs = (int)_baseline[i] - 6;  // Guarantee >= 6 count drop sensitivity
  int thr = (byPct < byAbs) ? byPct : byAbs;
  return (uint16_t)clampI(thr, 3, 4500);
}

void TouchDsp::pushGesture(TouchGestureType t, uint8_t plate, uint16_t holdMs) {
  if (_gLen >= G_CAP) {
    _gHead = (_gHead + 1) % G_CAP;
    _gLen--;
  }
  uint8_t tail = (_gHead + _gLen) % G_CAP;
  _gBuf[tail] = { t, plate, holdMs };
  _gLen++;
}

bool TouchDsp::popGesture(TouchGesture& out) {
  if (_gLen == 0) return false;
  out = _gBuf[_gHead];
  _gHead = (_gHead + 1) % G_CAP;
  _gLen--;
  return true;
}

void TouchDsp::clearPendingTaps() {
  memset(_tapCount, 0, sizeof(_tapCount));
  memset(_tapDeadline, 0, sizeof(_tapDeadline));
}

void TouchDsp::tick10ms(unsigned long now) {
  _histPos = (_histPos + 1) % 3;
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint16_t r = touchRead(TOUCH_PINS[i]);
    _hist[i][_histPos] = r;
    _rawFilt[i] = median3(_hist[i][0], _hist[i][1], _hist[i][2]);
  }

  if (_calActive) {
    for (uint8_t i = 0; i < TOUCH_COUNT; i++) _calSum[i] += _rawFilt[i];
    _calStep++;
    if (_calStep >= 25) {
      for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
        _baseline[i] = clampF((float)_calSum[i] / 25.0f, 12.0f, 5000.0f);
      }
      _calActive = false;
    }
    return;
  }

  // Update individual plate states with hysteresis & slow idle drift tracking
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint16_t thr = getPressThr(i);
    uint16_t relThr = (uint16_t)clampI((int)thr + 3, 5, (int)_baseline[i]);
    bool rawDown = _active[i] ? (_rawFilt[i] < relThr) : (_rawFilt[i] < thr);

    if (rawDown != _candState[i]) {
      _candState[i] = rawDown;
      _candCount[i] = 1;
    } else if (_candCount[i] < 255) {
      _candCount[i]++;
    }

    if (_candCount[i] >= 3 && rawDown != _active[i]) {
      _active[i] = rawDown;
      if (rawDown) {
        _pressStart[i] = now;
        _holdBackSent[i] = false;
        pushGesture(TG_PRESS, i, 0);
      } else {
        uint16_t held = (uint16_t)elapsedMs((uint32_t)now, (uint32_t)_pressStart[i]);
        pushGesture(TG_RELEASE, i, held);
        // Only emit tap if not part of an active chord or hold-back
        bool suppress = _lr2sSent || _lr5sSent || _ch2sSent || _holdBackSent[i];
        if (!suppress && held <= TOUCH_TAP_MAX_MS) {
          _tapCount[i]++;
          _tapDeadline[i] = now + TOUCH_MULTITAP_MS;
        }
      }
    }

    // Slow adaptive baseline when untouched (never drifts downward during hold)
    if (!_active[i] && _rawFilt[i] >= thr) {
      _baseline[i] = _baseline[i] * 0.996f + (float)_rawFilt[i] * 0.004f;
    }
  }

  // ---- Chord 1: Left + Right (2s = Wi-Fi Connect, 5s = Force Setup AP) ----
  bool lrDown = _active[PL_LEFT] && _active[PL_RIGHT];
  _chordActive = false;
  _chordPct = 0;
  _chordHint[0] = '\0';

  if (lrDown) {
    if (_lrStartMs == 0) {
      _lrStartMs = now;
      _lr2sSent = false;
      _lr5sSent = false;
      _tapCount[PL_LEFT] = 0;
      _tapCount[PL_RIGHT] = 0;
    }
    unsigned long held = elapsedMs((uint32_t)now, (uint32_t)_lrStartMs);
    _chordActive = true;
    if (held < TOUCH_CHORD_2S_MS) {
      _chordPct = (uint8_t)((held * 100UL) / TOUCH_CHORD_2S_MS);
      strlcpy(_chordHint, "WIFI 2s...", sizeof(_chordHint));
    } else if (held < TOUCH_CHORD_5S_MS) {
      if (!_lr2sSent) {
        _lr2sSent = true;
        pushGesture(TG_CONNECT_WIFI, (1 << PL_LEFT) | (1 << PL_RIGHT), (uint16_t)held);
      }
      _chordPct = (uint8_t)(((held - TOUCH_CHORD_2S_MS) * 100UL) / (TOUCH_CHORD_5S_MS - TOUCH_CHORD_2S_MS));
      strlcpy(_chordHint, "SETUP AP 5s", sizeof(_chordHint));
    } else {
      if (!_lr5sSent) {
        _lr5sSent = true;
        pushGesture(TG_FORCE_AP, (1 << PL_LEFT) | (1 << PL_RIGHT), (uint16_t)held);
      }
      _chordPct = 100;
      strlcpy(_chordHint, "SETUP AP!", sizeof(_chordHint));
    }
  } else {
    _lrStartMs = 0;
    if (!_active[PL_LEFT] && !_active[PL_RIGHT]) {
      _lr2sSent = false;
      _lr5sSent = false;
    }
  }

  // ---- Chord 2: Cheek + Head (2s = Reset Stopwatch / Countdown) ----
  bool chDown = _active[PL_CHEEK] && _active[PL_HEAD];
  if (chDown && !lrDown) {
    if (_chStartMs == 0) {
      _chStartMs = now;
      _ch2sSent = false;
      _tapCount[PL_CHEEK] = 0;
      _tapCount[PL_HEAD] = 0;
    }
    unsigned long held = elapsedMs((uint32_t)now, (uint32_t)_chStartMs);
    _chordActive = true;
    _chordPct = (uint8_t)clampI((int)((held * 100UL) / TOUCH_CHORD_2S_MS), 0, 100);
    strlcpy(_chordHint, "RESET 2s", sizeof(_chordHint));
    if (held >= TOUCH_CHORD_2S_MS && !_ch2sSent) {
      _ch2sSent = true;
      pushGesture(TG_RESET_TIMER, (1 << PL_CHEEK) | (1 << PL_HEAD), (uint16_t)held);
      strlcpy(_chordHint, "RESET!", sizeof(_chordHint));
    }
  } else {
    _chStartMs = 0;
    if (!_active[PL_CHEEK] && !_active[PL_HEAD]) _ch2sSent = false;
  }

  // ---- Left Hold 800ms = Back ----
  if (_active[PL_LEFT] && !lrDown && !_holdBackSent[PL_LEFT]) {
    unsigned long held = elapsedMs((uint32_t)now, (uint32_t)_pressStart[PL_LEFT]);
    if (held >= TOUCH_BACK_HOLD_MS) {
      _holdBackSent[PL_LEFT] = true;
      _tapCount[PL_LEFT] = 0;
      pushGesture(TG_HOLD_BACK, PL_LEFT, (uint16_t)held);
    }
  }

  // ---- Flush Tap / Double-Tap deadlines ----
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    if (_tapCount[i] > 0 && timeReached((uint32_t)now, (uint32_t)_tapDeadline[i])) {
      if (_tapCount[i] >= 2) {
        pushGesture(TG_DOUBLE_TAP, i, 0);
      } else {
        pushGesture(TG_TAP, i, 0);
      }
      _tapCount[i] = 0;
    }
  }
}

void TouchDsp::configureDeepSleepWakeup() {
  // Uses Arduino ESP32 core 3.x native touch-ng wakeup API (no legacy driver conflict)
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint16_t base = (uint16_t)_baseline[i];
    if (base < 10) base = 40;
    uint16_t wakeThr = (uint16_t)clampI((int)(base * 72 / 100), 4, (int)base - 5);
    touchSleepWakeUpEnable(TOUCH_PINS[i], wakeThr);
  }
}
