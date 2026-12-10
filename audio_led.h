#pragma once

// ============================================================================
//  NobyOS 2.0 — Non-Blocking Audio Synth & Dual-LED PWM Engine
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

struct SynthNote {
  uint16_t fStart;    // Hz (0 = silence / rest)
  uint16_t fEnd;      // Hz (for smooth pitch glide)
  uint16_t durMs;     // note duration
  uint8_t  vibHz;     // vibrato rate (0 = off)
  uint8_t  vibDepth;  // vibrato +/- Hz (scaled x4)
};

class AudioLed {
public:
  void begin(const RobotConfig* cfg);
  void tick10ms(unsigned long now);

  // Audio controls
  void playSound(SoundId id);
  void playTone(uint16_t freqHz, uint16_t durMs);
  void playGlide(uint16_t fStart, uint16_t fEnd, uint16_t durMs, uint8_t vibHz = 0, uint8_t vibDepth = 0);
  void playRtttl(const char* rtttlOrPreset);
  void clearAudio();
  bool isAudioActive() const { return _playing; }

  // LED controls
  void setPattern(LedPattern pat, uint16_t holdMs = 0);
  void pulsePink(uint16_t ms = 450);
  void toggleManualD2();
  void toggleManualD12();
  uint8_t getD2Duty()  const { return _d2Duty; }
  uint8_t getD12Duty() const { return _d12Duty; }

private:
  const RobotConfig* _cfg = nullptr;

  static const int Q_CAP = 24;
  SynthNote _q[Q_CAP];
  uint8_t   _qHead = 0;
  uint8_t   _qLen  = 0;
  SynthNote _cur   = {0, 0, 0, 0, 0};
  unsigned long _noteStart = 0;
  unsigned long _noteEnd   = 0;
  uint32_t  _lastFreq = 0;
  bool      _playing  = false;

  // LED state
  LedPattern _basePat  = LED_PAT_BREATH;
  LedPattern _ovrPat   = LED_PAT_OFF;
  unsigned long _ovrUntil = 0;
  bool _manualOvrD2  = false;
  bool _manualOvrD12 = false;
  uint8_t _manualValD2  = 0;
  uint8_t _manualValD12 = 0;
  uint8_t _d2Duty  = 0;
  uint8_t _d12Duty = 0;

  void enqueue(uint16_t f0, uint16_t f1, uint16_t durMs, uint8_t vibHz = 0, uint8_t vibDepth = 0);
  void applyBuzzerFreq(uint16_t freqHz);
  void silenceBuzzer();
  void updateAudio(unsigned long now);
  void updateLeds(unsigned long now);
};

extern AudioLed audioLed;
