#include "touch_dsp.h"
#include <esp_sleep.h>
#include <string.h>

TouchDsp touchDsp;

static const uint32_t TOUCH_STUCK_MS     = 15000UL;
static const int      TOUCH_RELEASE_HYST = 3; // Review against real raw touch logs on hardware
static const uint32_t RTC_TOUCH_MAGIC    = 0x54434831UL;

RTC_DATA_ATTR static uint32_t s_rtcTouchMagic = 0;
RTC_DATA_ATTR static float    s_rtcSavedBase[TOUCH_COUNT] = {};

void TouchDsp::begin(const RobotConfig* cfg, bool wokeByTouch) {
  _cfg = cfg;
  memset(_hist, 0, sizeof(_hist));
  memset(_active, 0, sizeof(_active));
  memset(_candState, 0, sizeof(_candState));
  memset(_candCount, 0, sizeof(_candCount));
  memset(_pressStart, 0, sizeof(_pressStart));
  memset(_holdBackSent, 0, sizeof(_holdBackSent));
  memset(_stuckLock, 0, sizeof(_stuckLock));
  memset(_stuckAtMs, 0, sizeof(_stuckAtMs));
  memset(_tapCount, 0, sizeof(_tapCount));
  memset(_tapDeadline, 0, sizeof(_tapDeadline));

  bool hasSavedBase = (s_rtcTouchMagic == RTC_TOUCH_MAGIC);

  // Take initial baseline quickly; reject readings taken while a pad looks touched/unstable
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    uint32_t sum = 0;
    uint16_t mn = 65535, mx = 0;
    for (int r = 0; r < 6; r++) {
      uint16_t v = touchRead(TOUCH_PINS[i]);
      sum += v;
      if (v < mn) mn = v;
      if (v > mx) mx = v;
      _hist[i][r % 3] = v;
    }
    uint16_t avg = (uint16_t)(sum / 6);
    _rawFilt[i] = avg;

    bool noisy = (avg > 0 && (mx - mn) > (uint16_t)(avg * 0.15f + 8.0f));
    bool looksTouched = hasSavedBase && (avg < (uint16_t)(s_rtcSavedBase[i] * 0.90f));
    if (hasSavedBase && (wokeByTouch || noisy || looksTouched)) {
      _baseline[i] = clampF(s_rtcSavedBase[i], 12.0f, 5000.0f);
    } else if (!noisy) {
      _baseline[i] = clampF((float)avg, 12.0f, 5000.0f);
      s_rtcSavedBase[i] = _baseline[i];
    } else {
      _baseline[i] = clampF((float)mx, 12.0f, 5000.0f);
    }
  }
  s_rtcTouchMagic = RTC_TOUCH_MAGIC;
  _calActive = false;
}

bool TouchDsp::startCalibration() {
  // Reject manual calibration if any pad is currently pressed/touched
  if (anyActive()) return false;
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    if (_rawFilt[i] < getPressThr(i)) return false;
    _calPrevBase[i] = _baseline[i];
    _calMin[i] = 65535;
    _calMax[i] = 0;
  }
  _calActive = true;
  _calStep = 0;
  memset(_calSum, 0, sizeof(_calSum));
  memset(_active, 0, sizeof(_active));
  memset(_tapCount, 0, sizeof(_tapCount));
  return true;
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
    for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
      uint16_t v = _rawFilt[i];
      _calSum[i] += v;
      if (v < _calMin[i]) _calMin[i] = v;
      if (v > _calMax[i]) _calMax[i] = v;
    }
    _calStep++;
    if (_calStep >= 25) {
      for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
        float avg = (float)_calSum[i] / 25.0f;
        bool unstable = (_calMax[i] - _calMin[i]) > (uint16_t)(avg * 0.15f + 10.0f);
        bool touched  = (_calPrevBase[i] > 12.0f) && (avg < _calPrevBase[i] * 0.88f);
        if (!unstable && !touched) {
          _baseline[i] = clampF(avg, 12.0f, 5000.0f);
          s_rtcSavedBase[i] = _baseline[i];
        } else {
          _baseline[i] = _calPrevBase[i];
        }
      }
      _calActive = false;
    }
    return;
  }

  // Update individual plate states with hysteresis, stuck-pad recovery & adaptive baseline
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    if (_stuckLock[i]) {
      // If a finger held for >15s is lifted, snap baseline back up fast with zero events
      if ((float)_rawFilt[i] > _baseline[i]) {
        _baseline[i] = _baseline[i] * 0.7f + (float)_rawFilt[i] * 0.3f;
      }
      uint16_t newThr = getPressThr(i);
      if (_rawFilt[i] >= newThr && elapsedMs((uint32_t)now, _stuckAtMs[i]) >= 1000UL) {
        _stuckLock[i] = false;
        _candState[i] = false;
        _candCount[i] = 0;
        s_rtcSavedBase[i] = _baseline[i];
      }
      continue;
    }

    uint16_t thr = getPressThr(i);
    uint16_t relThr = (uint16_t)clampI((int)thr + TOUCH_RELEASE_HYST, 5, (int)_baseline[i]);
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

    // Stuck-pad recovery: recalibrate if held longer than 15 s and ignore events until released
    if (_active[i] && elapsedMs((uint32_t)now, (uint32_t)_pressStart[i]) >= TOUCH_STUCK_MS) {
      _active[i] = false;
      _candState[i] = false;
      _candCount[i] = 0;
      _holdBackSent[i] = true;
      _tapCount[i] = 0;
      _stuckLock[i] = true;
      _stuckAtMs[i] = (uint32_t)now;
      _baseline[i] = clampF((float)_rawFilt[i], 12.0f, 5000.0f);
      continue;
    }

    // Slow adaptive baseline when untouched (never drifts downward during hold)
    if (!_active[i] && _rawFilt[i] >= thr) {
      float alpha = ((float)_rawFilt[i] > _baseline[i]) ? 0.02f : 0.004f;
      _baseline[i] = _baseline[i] * (1.0f - alpha) + (float)_rawFilt[i] * alpha;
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
    s_rtcSavedBase[i] = (float)base;
    uint16_t wakeThr = (uint16_t)clampI((int)(base * 72 / 100), 4, (int)base - 5);
    touchSleepWakeUpEnable(TOUCH_PINS[i], wakeThr);
  }
  s_rtcTouchMagic = RTC_TOUCH_MAGIC;
}
