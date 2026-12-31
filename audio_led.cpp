#include "audio_led.h"
#include <math.h>

AudioLed audioLed;

void AudioLed::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  pinMode(STATUS_LED_PIN, OUTPUT);
  pinMode(PINK_LED_PIN,   OUTPUT);
  pinMode(BUZZER_PIN,     OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  digitalWrite(PINK_LED_PIN,   LOW);
  digitalWrite(BUZZER_PIN,     LOW);

  // Separate frequencies/resolutions prevent LEDC timer sharing between LEDs & buzzer
  ledcAttach(STATUS_LED_PIN, 5000, 8);
  ledcAttach(PINK_LED_PIN,   5000, 8);
  ledcAttach(BUZZER_PIN,     2400, 10);

  ledcWrite(STATUS_LED_PIN, 0);
  ledcWrite(PINK_LED_PIN,   0);
  ledcWrite(BUZZER_PIN,     0);
}

void AudioLed::hwTone(uint32_t freqHz, uint32_t duty) {
  ledcChangeFrequency(BUZZER_PIN, clampI((int)freqHz, 80, 6000), 10);
  ledcWrite(BUZZER_PIN, clampI((int)duty, 0, 512));
}

void AudioLed::hwSilence() {
  ledcWrite(BUZZER_PIN, 0);
}

void AudioLed::pulseLap4ms() {
  // Single crisp 4ms tick ALWAYS fires on lap (even when UI buzzer is OFF)
  if (_alarmActive) return;
  uint32_t vol = _cfg ? clampI(_cfg->buzzerVolume, 10, 100) : 70;
  uint32_t duty = map(vol, 10, 100, 80, 511);
  hwTone(2600, duty);
  delayMicroseconds(4000);
  hwSilence();
}

void AudioLed::pulseSoftChirp() {
  if (_alarmActive || !_cfg || !_cfg->roamBuzzerEnabled) return;
  hwTone(1650, 120);
  _toneActive = true;
  _toneEndMs = millis() + 35;
}

void AudioLed::startAlarmBuzzer() {
  _alarmActive = true;
  _alarmStartMs = millis();
  setPattern(LED_PAT_ALARM, 0);
}

void AudioLed::stopAlarmBuzzer() {
  _alarmActive = false;
  hwSilence();
  _ovrPat = LED_PAT_OFF;
}

void AudioLed::playSound(SoundId id) {
  if (id == SND_LAP_4MS)     { pulseLap4ms(); return; }
  if (id == SND_ALARM_START) { startAlarmBuzzer(); return; }
  if (id == SND_ALARM_STOP)  { stopAlarmBuzzer(); return; }

  // All regular UI/robot sounds respect buzzerEnabled (OFF by default)
  if (!_cfg || !_cfg->buzzerEnabled || _alarmActive) return;

  uint32_t vol = clampI(_cfg->buzzerVolume, 10, 100);
  uint32_t duty = map(vol, 10, 100, 40, 480);
  if (id == SND_HAPPY) {
    hwTone(1320, duty);
    _toneActive = true;
    _toneEndMs = millis() + 65;
  } else if (id == SND_CONFIRM) {
    hwTone(1760, duty);
    _toneActive = true;
    _toneEndMs = millis() + 45;
  } else if (id == SND_CLICK) {
    hwTone(2100, duty);
    _toneActive = true;
    _toneEndMs = millis() + 18;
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
  setPattern(LED_PAT_TOUCH, ms);
}

void AudioLed::setSleepLedsOff() {
  hwSilence();
  _d2Duty = 0;
  _d12Duty = 0;
  ledcWrite(STATUS_LED_PIN, 0);
  ledcWrite(PINK_LED_PIN, 0);
}

void AudioLed::tick10ms(unsigned long now) {
  if (_alarmActive) {
    // Clean pulsing alarm: double-beep every second, always audible
    unsigned long phase = elapsedMs((uint32_t)now, (uint32_t)_alarmStartMs) % 1000UL;
    uint32_t vol = _cfg ? clampI(_cfg->buzzerVolume, 20, 100) : 80;
    uint32_t duty = map(vol, 10, 100, 120, 511);
    if (phase < 120) {
      hwTone(2200, duty);
    } else if (phase >= 200 && phase < 320) {
      hwTone(2650, duty);
    } else if (phase >= 400 && phase < 520) {
      hwTone(2200, duty);
    } else {
      hwSilence();
    }
  } else if (_toneActive) {
    if (timeReached((uint32_t)now, (uint32_t)_toneEndMs)) {
      _toneActive = false;
      hwSilence();
    }
  }

  updateLeds(now);
}

void AudioLed::updateLeds(unsigned long now) {
  LedPattern pat = _basePat;
  if (_ovrPat != LED_PAT_OFF) {
    if (!timeReached((uint32_t)now, (uint32_t)_ovrUntil)) pat = _ovrPat;
    else _ovrPat = LED_PAT_OFF;
  }
  if (_alarmActive) pat = LED_PAT_ALARM;

  uint8_t d2 = 0, d12 = 0;
  switch (pat) {
    case LED_PAT_OFF:
      d2 = 0; d12 = 0;
      break;
    case LED_PAT_BREATH: {
      float b = 0.5f + 0.5f * sinf(now * 0.0022f);
      d2 = (uint8_t)(4 + b * 22);
      d12 = 0;
      break;
    }
    case LED_PAT_TOUCH:
      d2 = 160; d12 = 210;
      break;
    case LED_PAT_WIFI:
      d2 = ((now / 120) % 2) ? 180 : 12;
      d12 = 0;
      break;
    case LED_PAT_ALARM:
      d2 = ((now / 180) % 2) ? 255 : 0;
      d12 = ((now / 180) % 2) ? 0 : 255;
      break;
    case LED_PAT_CALM:
      d2 = 12; d12 = 10;
      break;
  }

  if (d2 != _d2Duty)   { _d2Duty = d2;   ledcWrite(STATUS_LED_PIN, d2); }
  if (d12 != _d12Duty) { _d12Duty = d12; ledcWrite(PINK_LED_PIN,   d12); }
}
