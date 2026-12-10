#include "audio_led.h"
#include <math.h>
#include <string.h>

AudioLed audioLed;

void AudioLed::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  // Init pins cleanly; GPIO 12 (MTDI) only configured after boot
  pinMode(STATUS_LED_PIN, OUTPUT);
  pinMode(PINK_LED_PIN,   OUTPUT);
  pinMode(BUZZER_PIN,     OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  digitalWrite(PINK_LED_PIN,   LOW);
  digitalWrite(BUZZER_PIN,     LOW);

  // Separate frequencies & resolutions prevent timer sharing between LEDs and Buzzer
  ledcAttach(STATUS_LED_PIN, 5000, 8);
  ledcAttach(PINK_LED_PIN,   5000, 8);
  ledcAttach(BUZZER_PIN,     2100, 10);

  ledcWrite(STATUS_LED_PIN, 0);
  ledcWrite(PINK_LED_PIN,   0);
  ledcWrite(BUZZER_PIN,     0);
}

void AudioLed::enqueue(uint16_t f0, uint16_t f1, uint16_t durMs, uint8_t vibHz, uint8_t vibDepth) {
  if (_qLen >= Q_CAP) return;
  uint8_t tail = (_qHead + _qLen) % Q_CAP;
  _q[tail] = { f0, f1, durMs, vibHz, vibDepth };
  _qLen++;
}

void AudioLed::clearAudio() {
  _qHead = 0;
  _qLen  = 0;
  _playing = false;
  silenceBuzzer();
}

void AudioLed::silenceBuzzer() {
  ledcWrite(BUZZER_PIN, 0);
  _lastFreq = 0;
}

void AudioLed::applyBuzzerFreq(uint16_t freqHz) {
  if (!_cfg || !_cfg->buzzerEnabled || freqHz < 60) {
    silenceBuzzer();
    return;
  }
  uint32_t f = clampI((int)freqHz, 60, 7500);
  if (abs((int)f - (int)_lastFreq) >= 4) {
    ledcChangeFrequency(BUZZER_PIN, f, 10);
    _lastFreq = f;
  }
  // Map 10..100% volume to 35..511 duty (50% square wave max)
  uint32_t duty = map(clampI(_cfg->buzzerVolume, 10, 100), 10, 100, 35, 511);
  ledcWrite(BUZZER_PIN, duty);
}

void AudioLed::playTone(uint16_t freqHz, uint16_t durMs) {
  clearAudio();
  if (!_cfg || !_cfg->buzzerEnabled) return;
  enqueue(freqHz, freqHz, durMs, 0, 0);
}

void AudioLed::playGlide(uint16_t fStart, uint16_t fEnd, uint16_t durMs, uint8_t vibHz, uint8_t vibDepth) {
  clearAudio();
  if (!_cfg || !_cfg->buzzerEnabled) return;
  enqueue(fStart, fEnd, durMs, vibHz, vibDepth);
}

void AudioLed::playSound(SoundId id) {
  clearAudio();
  if (!_cfg || !_cfg->buzzerEnabled || id == SND_NONE) return;

  switch (id) {
    case SND_WAKE:
      enqueue(660,  880,  70);
      enqueue(0,    0,    25);
      enqueue(988,  1319, 80);
      enqueue(1319, 1760, 130);
      break;
    case SND_HAPPY:
      enqueue(1047, 1319, 75);
      enqueue(0,    0,    20);
      enqueue(1568, 2093, 120, 12, 8);
      break;
    case SND_LOVE:
      enqueue(988,  1175, 90,  8, 6);
      enqueue(0,    0,    25);
      enqueue(1319, 1568, 130, 10, 8);
      enqueue(1568, 1760, 180, 14, 10);
      break;
    case SND_CURIOUS:
      enqueue(1100, 1850, 130);
      enqueue(0,    0,    40);
      enqueue(1700, 2200, 80);
      break;
    case SND_PLAYFUL:
      enqueue(1400, 2200, 60);
      enqueue(0,    0,    20);
      enqueue(2200, 1600, 60);
      enqueue(0,    0,    20);
      enqueue(1800, 2700, 90);
      break;
    case SND_SURPRISED:
      enqueue(900,  3400, 90);
      enqueue(3400, 2800, 50);
      break;
    case SND_ANGRY:
      enqueue(320,  160,  160, 22, 12);
      enqueue(0,    0,    30);
      enqueue(240,  130,  200, 25, 10);
      break;
    case SND_SCARED:
      enqueue(2900, 2200, 70,  30, 35);
      enqueue(0,    0,    25);
      enqueue(3100, 2400, 70,  30, 35);
      break;
    case SND_SAD:
      enqueue(780,  520,  180);
      enqueue(0,    0,    40);
      enqueue(520,  340,  260);
      break;
    case SND_SLEEPY:
      enqueue(500,  260,  340, 4, 4);
      break;
    case SND_CLICK:
      enqueue(2200, 2400, 25);
      break;
    case SND_CONFIRM:
      enqueue(1568, 1568, 45);
      enqueue(0,    0,    20);
      enqueue(2093, 2093, 75);
      break;
    case SND_ALARM:
      enqueue(2400, 3200, 120);
      enqueue(3200, 2400, 120);
      enqueue(2400, 3200, 120);
      break;
    case SND_GAME_STEP0: enqueue(523,  523,  160); break; // C5
    case SND_GAME_STEP1: enqueue(659,  659,  160); break; // E5
    case SND_GAME_STEP2: enqueue(784,  784,  160); break; // G5
    case SND_GAME_STEP3: enqueue(1047, 1047, 160); break; // C6
    case SND_GAME_WIN:
      enqueue(784,  784,  80);
      enqueue(1047, 1047, 80);
      enqueue(1319, 1319, 80);
      enqueue(1568, 2093, 220, 10, 8);
      break;
    case SND_GAME_FAIL:
      enqueue(440,  330,  150);
      enqueue(330,  196,  280);
      break;
    case SND_REWARD_UP:
      enqueue(1175, 1760, 90);
      enqueue(1760, 2349, 110);
      break;
    case SND_REWARD_DN:
      enqueue(600,  350,  140);
      break;
    default:
      break;
  }
}

void AudioLed::playRtttl(const char* rtttlOrPreset) {
  if (!rtttlOrPreset || !rtttlOrPreset[0]) return;
  if (!_cfg || !_cfg->buzzerEnabled) return;

  const char* src = rtttlOrPreset;
  if (strcasecmp(src, "happy") == 0) {
    src = "Happy:d=8,o=5,b=160:c,e,g,4c6,p,g,4c6";
  } else if (strcasecmp(src, "fanfare") == 0) {
    src = "Fanfare:d=8,o=5,b=150:c,e,g,4c6,16g,2c6";
  } else if (strcasecmp(src, "lullaby") == 0) {
    src = "Lullaby:d=4,o=5,b=90:e,e,2g,e,e,2g,e,g,c6,b,2a";
  } else if (strcasecmp(src, "alert") == 0) {
    src = "Alert:d=16,o=6,b=180:c,e,c,e,c,e";
  }

  clearAudio();

  // Parse RTTTL header: name:d=...,o=...,b=...:notes
  const char* p = strchr(src, ':');
  p = p ? (p + 1) : src;

  int defDur = 4, defOct = 5, bpm = 120;
  while (*p && *p != ':') {
    while (*p == ' ' || *p == ',') p++;
    if (*p == 'd' && *(p + 1) == '=') { p += 2; defDur = clampI(atoi(p), 1, 32); }
    else if (*p == 'o' && *(p + 1) == '=') { p += 2; defOct = clampI(atoi(p), 4, 7); }
    else if (*p == 'b' && *(p + 1) == '=') { p += 2; bpm = clampI(atoi(p), 40, 300); }
    while (*p && *p != ',' && *p != ':') p++;
  }
  if (*p == ':') p++;

  static const uint16_t kNotes[12] = {
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494
  };
  uint32_t wholeMs = (60000UL * 4UL) / (uint32_t)bpm;

  while (*p && _qLen < Q_CAP - 1) {
    while (*p == ' ' || *p == ',') p++;
    if (!*p) break;

    int dur = 0;
    while (*p >= '0' && *p <= '9') dur = dur * 10 + (*p++ - '0');
    if (dur == 0) dur = defDur;

    char ch = *p ? *p++ : 'p';
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    bool sharp = false;
    if (*p == '#') { sharp = true; p++; }

    bool dotted = false;
    if (*p == '.') { dotted = true; p++; }

    int oct = 0;
    if (*p >= '4' && *p <= '7') oct = (*p++ - '0');
    if (*p == '.') { dotted = true; p++; }
    if (oct == 0) oct = defOct;

    uint32_t ms = wholeMs / (uint32_t)dur;
    if (dotted) ms = (ms * 3UL) / 2UL;

    int idx = -1;
    switch (ch) {
      case 'c': idx = 0;  break;
      case 'd': idx = 2;  break;
      case 'e': idx = 4;  break;
      case 'f': idx = 5;  break;
      case 'g': idx = 7;  break;
      case 'a': idx = 9;  break;
      case 'b': idx = 11; break;
      default:  idx = -1; break; // 'p' pause
    }

    if (idx < 0) {
      enqueue(0, 0, (uint16_t)clampI((int)ms, 20, 2000));
    } else {
      if (sharp && idx < 11) idx++;
      uint16_t f = kNotes[idx];
      if (oct > 4) f <<= (oct - 4);
      uint16_t playMs = (uint16_t)clampI((int)(ms * 85 / 100), 20, 1800);
      enqueue(f, f, playMs);
      if (ms > playMs + 10) enqueue(0, 0, (uint16_t)(ms - playMs));
    }
    while (*p && *p != ',') p++;
  }
}

void AudioLed::setPattern(LedPattern pat, uint16_t holdMs) {
  if (holdMs > 0) {
    _ovrPat = pat;
    _ovrUntil = millis() + holdMs;
  } else {
    _basePat = pat;
  }
}

void AudioLed::pulsePink(uint16_t ms) {
  _ovrPat = LED_PAT_TOUCH;
  _ovrUntil = millis() + ms;
}

void AudioLed::toggleManualD2() {
  _manualOvrD2 = !_manualOvrD2;
  _manualValD2 = _manualOvrD2 ? 200 : 0;
}

void AudioLed::toggleManualD12() {
  _manualOvrD12 = !_manualOvrD12;
  _manualValD12 = _manualOvrD12 ? 200 : 0;
}

void AudioLed::updateAudio(unsigned long now) {
  if (!_cfg || !_cfg->buzzerEnabled) {
    if (_playing) clearAudio();
    return;
  }

  if (_playing && now >= _noteEnd) {
    _playing = false;
    if (_qLen == 0) silenceBuzzer();
  }

  if (!_playing && _qLen > 0) {
    _cur = _q[_qHead];
    _qHead = (_qHead + 1) % Q_CAP;
    _qLen--;
    _noteStart = now;
    _noteEnd   = now + _cur.durMs;
    _playing   = true;
  }

  if (_playing) {
    if (_cur.fStart == 0) {
      silenceBuzzer();
    } else {
      float t = (_cur.durMs > 0) ? clampF((float)(now - _noteStart) / (float)_cur.durMs, 0.0f, 1.0f) : 1.0f;
      float f = (float)_cur.fStart + ((float)_cur.fEnd - (float)_cur.fStart) * t;
      if (_cur.vibHz > 0 && _cur.vibDepth > 0) {
        float sec = (float)(now - _noteStart) * 0.001f;
        f += sinf(6.28318f * (float)_cur.vibHz * sec) * (float)(_cur.vibDepth * 4);
      }
      applyBuzzerFreq((uint16_t)clampI((int)f, 60, 7500));
    }
  }
}

void AudioLed::updateLeds(unsigned long now) {
  LedPattern pat = (now < _ovrUntil) ? _ovrPat : _basePat;
  uint8_t d2 = 0, d12 = 0;
  float t = (float)now * 0.001f;

  switch (pat) {
    case LED_PAT_OFF:
      d2 = 0; d12 = 0;
      break;
    case LED_PAT_BREATH: {
      float s = 0.5f + 0.5f * sinf(t * 1.8f);
      d2  = (uint8_t)(s * s * 65.0f);
      d12 = (uint8_t)(s * s * 40.0f);
      break;
    }
    case LED_PAT_HEARTBEAT: {
      uint32_t ph = now % 1200UL;
      float beat = (ph < 120) ? sinf((float)ph / 120.0f * 3.1416f) :
                   (ph >= 180 && ph < 320) ? 0.7f * sinf((float)(ph - 180) / 140.0f * 3.1416f) : 0.0f;
      d12 = (uint8_t)(20 + beat * 235.0f);
      d2  = (uint8_t)(10 + beat * 90.0f);
      break;
    }
    case LED_PAT_SPARKLE:
      d2  = ((now / 90) % 2 == 0) ? 180 : 30;
      d12 = ((now / 70) % 3 == 0) ? 240 : 45;
      break;
    case LED_PAT_TOUCH:
      d12 = 240;
      d2  = 90;
      break;
    case LED_PAT_ALERT:
      d2  = ((now / 120) % 2 == 0) ? 255 : 0;
      d12 = ((now / 120) % 2 == 1) ? 255 : 0;
      break;
    case LED_PAT_GAME:
      d2  = (uint8_t)(40 + 80 * (0.5f + 0.5f * sinf(t * 5.0f)));
      d12 = (uint8_t)(40 + 120 * (0.5f + 0.5f * cosf(t * 5.0f)));
      break;
    case LED_PAT_CALM:
      d2  = 18;
      d12 = 28;
      break;
  }

  if (_manualOvrD2)  d2  = _manualValD2;
  if (_manualOvrD12) d12 = _manualValD12;

  _d2Duty  = d2;
  _d12Duty = d12;
  ledcWrite(STATUS_LED_PIN, d2);
  ledcWrite(PINK_LED_PIN,   d12);
}

void AudioLed::tick10ms(unsigned long now) {
  updateAudio(now);
  updateLeds(now);
}
