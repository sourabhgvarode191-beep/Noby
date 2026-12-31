#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Touch DSP (Verified Pins: 33 Cheek, 4 Head, 32 Right, 15 Left)
//  Supports bare-hand resistive GND bridge + deep-sleep touchpad wakeup.
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

class TouchDsp {
public:
  void begin(const RobotConfig* cfg, bool wokeByTouch = false);
  bool startCalibration();
  void tick10ms(unsigned long now);

  bool popGesture(TouchGesture& out);
  void clearPendingTaps();
  bool isCalibrating() const { return _calActive; }

  bool     isActive(uint8_t i) const { return i < TOUCH_COUNT ? _active[i] : false; }
  bool     anyActive()         const { return _active[0] || _active[1] || _active[2] || _active[3]; }
  uint16_t getRaw(uint8_t i)   const { return i < TOUCH_COUNT ? _rawFilt[i] : 0; }
  uint16_t getBase(uint8_t i)  const { return i < TOUCH_COUNT ? (uint16_t)_baseline[i] : 0; }

  // Active chord progress bar (for 2s Wi-Fi connect / 5s Force AP / 2s Timer Reset)
  bool        isChordActive() const { return _chordActive; }
  uint8_t     getChordPct()   const { return _chordPct; }
  const char* getChordHint()  const { return _chordHint; }

  // Configure ESP32 deep sleep wakeup on ANY of the 4 touch plates
  void configureDeepSleepWakeup();

private:
  const RobotConfig* _cfg = nullptr;

  uint16_t _hist[TOUCH_COUNT][3];
  uint8_t  _histPos = 0;
  uint16_t _rawFilt[TOUCH_COUNT];
  float    _baseline[TOUCH_COUNT];

  bool          _active[TOUCH_COUNT];
  bool          _candState[TOUCH_COUNT];
  uint8_t       _candCount[TOUCH_COUNT];
  unsigned long _pressStart[TOUCH_COUNT];
  bool          _holdBackSent[TOUCH_COUNT];
  bool          _stuckLock[TOUCH_COUNT];
  uint32_t      _stuckAtMs[TOUCH_COUNT];

  uint8_t       _tapCount[TOUCH_COUNT];
  unsigned long _tapDeadline[TOUCH_COUNT];

  // Chords
  unsigned long _lrStartMs = 0;
  unsigned long _lrLastHeldMs = 0;
  bool          _lrArmed2s = false;
  bool          _lr5sSent  = false;
  unsigned long _chStartMs = 0;
  bool          _ch2sSent  = false;
  bool          _chordSuppressAll = false;
  bool          _chordActive = false;
  uint8_t       _chordPct    = 0;
  char          _chordHint[16] = {0};

  // Non-blocking baseline calibration
  bool     _calActive = false;
  uint8_t  _calStep   = 0;
  uint32_t _calSum[TOUCH_COUNT];
  uint16_t _calMin[TOUCH_COUNT];
  uint16_t _calMax[TOUCH_COUNT];
  float    _calPrevBase[TOUCH_COUNT];

  static const int G_CAP = 16;
  TouchGesture _gBuf[G_CAP];
  uint8_t _gHead = 0;
  uint8_t _gLen  = 0;

  void pushGesture(TouchGestureType t, uint8_t plate, uint16_t holdMs = 0);
  uint16_t median3(uint16_t a, uint16_t b, uint16_t c) const;
  uint16_t getPressThr(uint8_t i) const;
};

extern TouchDsp touchDsp;
