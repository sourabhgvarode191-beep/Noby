#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Silent-by-Default Audio (4ms Lap Pulse + Alarm) & LED PWM
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

class AudioLed {
public:
  void begin(const RobotConfig* cfg);
  void tick10ms(unsigned long now);

  // Silent when cfg->buzzerEnabled == false
  void playSound(SoundId id);

  // ALWAYS works regardless of buzzerEnabled (explicit user spec):
  void pulseLap4ms();       // Single crisp 4ms buzz on stopwatch lap
  void pulseSoftChirp();    // Optional soft chirp (only when roamBuzzerEnabled == true)
  void startAlarmBuzzer();  // Pulsing alarm tone until stopped
  void stopAlarmBuzzer();
  bool isAlarmBuzzing() const { return _alarmActive; }

  // LEDs
  void setPattern(LedPattern pat, uint16_t holdMs = 0);
  void pulsePink(uint16_t ms = 350);
  void setSleepLedsOff();
  uint8_t getD2Duty()  const { return _d2Duty; }
  uint8_t getD12Duty() const { return _d12Duty; }

private:
  const RobotConfig* _cfg = nullptr;

  bool          _alarmActive = false;
  unsigned long _alarmStartMs = 0;

  bool          _toneActive = false;
  unsigned long _toneEndMs  = 0;

  LedPattern    _basePat  = LED_PAT_BREATH;
  LedPattern    _ovrPat   = LED_PAT_OFF;
  unsigned long _ovrUntil = 0;
  uint8_t       _d2Duty   = 0;
  uint8_t       _d12Duty  = 0;

  void hwTone(uint32_t freqHz, uint32_t duty);
  void hwSilence();
  void updateLeds(unsigned long now);
};

extern AudioLed audioLed;
