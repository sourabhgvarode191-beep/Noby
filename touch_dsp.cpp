#include "touch_dsp.h"
#include <string.h>

TouchDsp touchDsp;

void TouchDsp::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  memset(_hist, 0, sizeof(_hist));
  memset(_active, 0, sizeof(_active));
  memset(_candState, 0, sizeof(_candState));
  memset(_candCount, 0, sizeof(_candCount));
  memset(_pressStart, 0, sizeof(_pressStart));
  memset(_longSent, 0, sizeof(_longSent));
  memset(_deepSent, 0, sizeof(_deepSent));
  memset(_tapCount, 0, sizeof(_tapCount));
  memset(_tapDeadline, 0, sizeof(_tapDeadline));
  memset(_pokeScore, 0, sizeof(_pokeScore));
  memset(_intensity, 0, sizeof(_intensity));

  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint16_t v = 0;
    for (int r = 0; r < 3; r++) v = touchRead(TOUCH_PINS[i]);
    _hist[i][0] = _hist[i][1] = _hist[i][2] = v;
    _rawFilt[i] = v;
    _baseline[i] = clampF((float)v, 15.0f, 5000.0f);
  }
  startCalibration();
}

void TouchDsp::startCalibration() {
  _calActive = true;
  _calStep   = 0;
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
  if (i >= TOUCH_COUNT) return 20;
  uint8_t sens = _cfg ? clampI(_cfg->touchSensPct, 48, 92) : 76;
  int thr = (int)(_baseline[i] * (float)sens / 100.0f);
  return (uint16_t)clampI(thr, 6, 4500);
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

void TouchDsp::recordSwipeSample(uint8_t plate, unsigned long now) {
  if (_swipeLen > 0 && _swipeHist[_swipeLen - 1] == plate) return;
  if (_swipeLen == 4) {
    for (int i = 0; i < 3; i++) {
      _swipeHist[i] = _swipeHist[i + 1];
      _swipeTs[i]   = _swipeTs[i + 1];
    }
    _swipeLen = 3;
  }
  _swipeHist[_swipeLen] = plate;
  _swipeTs[_swipeLen]   = now;
  _swipeLen++;

  if (_swipeLen >= 3 && (now - _lastSwipeMs > 700)) {
    uint8_t a = _swipeHist[_swipeLen - 3];
    uint8_t b = _swipeHist[_swipeLen - 2];
    uint8_t c = _swipeHist[_swipeLen - 1];
    unsigned long span = now - _swipeTs[_swipeLen - 3];
    if (span <= TOUCH_SWIPE_WIN_MS) {
      if (a + 1 == b && b + 1 == c) {
        _lastSwipeMs = now;
        _swipeLen = 0;
        pushGesture(TG_SWIPE_FWD, c, (uint16_t)span);
      } else if (a == b + 1 && b == c + 1) {
        _lastSwipeMs = now;
        _swipeLen = 0;
        pushGesture(TG_SWIPE_REV, c, (uint16_t)span);
      }
    }
  }
}

void TouchDsp::tick10ms(unsigned long now) {
  _histPos = (_histPos + 1) % 3;
  bool anyActive = false;

  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint16_t raw = touchRead(TOUCH_PINS[i]);
    _hist[i][_histPos] = raw;
    _rawFilt[i] = median3(_hist[i][0], _hist[i][1], _hist[i][2]);
  }

  // Non-blocking calibration accumulator (40 samples * 10ms = 400ms)
  if (_calActive) {
    for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
      _calSum[i] += _rawFilt[i];
    }
    _calStep++;
    if (_calStep >= 40) {
      for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
        _baseline[i] = clampF((float)_calSum[i] / 40.0f, 15.0f, 5000.0f);
      }
      _calActive = false;
      Serial.printf("[TOUCH] Calibrated baselines: %u %u %u %u\n",
                    (unsigned)_baseline[0], (unsigned)_baseline[1],
                    (unsigned)_baseline[2], (unsigned)_baseline[3]);
    }
    return;
  }

  uint8_t sens = _cfg ? clampI(_cfg->touchSensPct, 48, 92) : 76;

  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    // Exponential decay for sliding-window poke counter
    _pokeScore[i] *= 0.996f;

    float base = _baseline[i];
    uint16_t pThr = (uint16_t)clampI((int)(base * sens / 100.0f), 6, 4500);
    uint16_t rThr = (uint16_t)clampI((int)(base * min(95, sens + 8) / 100.0f), pThr + 4, 4700);

    bool sampleActive = _active[i] ? (_rawFilt[i] < rThr) : (_rawFilt[i] < pThr);

    // 30ms debounce (3 consecutive samples)
    if (sampleActive != _candState[i]) {
      _candState[i] = sampleActive;
      _candCount[i] = 1;
    } else if (_candCount[i] < 3) {
      _candCount[i]++;
    }

    if (_candCount[i] >= 3 && _candState[i] != _active[i]) {
      _active[i] = _candState[i];
      if (_active[i]) {
        _pressStart[i] = now;
        _longSent[i]   = false;
        _deepSent[i]   = false;
        _lastAnyTouchMs = now;
        pushGesture(TG_PRESS, i, 0);
        recordSwipeSample(i, now);
      } else {
        uint16_t held = (uint16_t)min(65000UL, now - _pressStart[i]);
        _lastAnyTouchMs = now;
        pushGesture(TG_RELEASE, i, held);
        if (held < TOUCH_TAP_MAX_MS) {
          _tapCount[i]++;
          _tapDeadline[i] = now + TOUCH_MULTITAP_MS;
          _pokeScore[i] += 1.0f;
          if (_pokeScore[i] >= 4.2f) {
            _pokeScore[i] -= 1.6f;
            pushGesture(TG_RAPID_POKE, i, held);
          }
        }
      }
    }

    // Long / deep hold emission while held
    if (_active[i]) {
      anyActive = true;
      _lastAnyTouchMs = now;
      uint16_t held = (uint16_t)min(65000UL, now - _pressStart[i]);
      if (!_longSent[i] && held >= TOUCH_LONG_HOLD_MS) {
        _longSent[i] = true;
        pushGesture(TG_LONG_HOLD, i, held);
      }
      if (!_deepSent[i] && held >= TOUCH_DEEP_HOLD_MS) {
        _deepSent[i] = true;
        pushGesture(TG_DEEP_HOLD, i, held);
      }
    }

    // Multi-tap window flush
    if (_tapCount[i] > 0 && !_active[i] && now >= _tapDeadline[i]) {
      uint8_t n = _tapCount[i];
      _tapCount[i] = 0;
      if (n == 1)      pushGesture(TG_TAP, i, 0);
      else if (n == 2) pushGesture(TG_DOUBLE_TAP, i, 0);
      else             pushGesture(TG_TRIPLE_TAP, i, 0);
    }

    // Normalized contact intensity 0..100
    if (_rawFilt[i] >= base) {
      _intensity[i] = 0;
    } else {
      float frac = (base - (float)_rawFilt[i]) / max(10.0f, base * 0.55f);
      _intensity[i] = (uint8_t)clampI((int)(frac * 100.0f), 0, 100);
    }
  }

  // Dual chords
  bool pinch = _active[1] && _active[2];
  if (pinch && !_pinchLatched) {
    _pinchLatched = true;
    pushGesture(TG_CHORD_PINCH, 0x06, 0);
  } else if (!pinch) {
    _pinchLatched = false;
  }

  bool hug = _active[0] && _active[3];
  if (hug && !_hugLatched) {
    _hugLatched = true;
    pushGesture(TG_CHORD_HUG, 0x09, 0);
  } else if (!hug) {
    _hugLatched = false;
  }

  // Slow adaptive baseline drift compensation only when idle > 1200ms
  if (!anyActive && (now - _lastAnyTouchMs > 1200UL)) {
    for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
      // Only adapt upward or gently toward stable idle reading
      float diff = (float)_rawFilt[i] - _baseline[i];
      if (fabsf(diff) < _baseline[i] * 0.35f) {
        _baseline[i] = clampF(_baseline[i] + diff * 0.015f, 15.0f, 5000.0f);
      }
    }
  }
}
