#pragma once

// ============================================================================
//  NobyOS 2.0 — Capacitive Touch DSP & Multi-Gesture Decoder
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

class TouchDsp {
public:
  void begin(const RobotConfig* cfg);
  void startCalibration();                // non-blocking 400ms calibration
  void tick10ms(unsigned long now);

  bool popGesture(TouchGesture& out);
  bool isCalibrating() const { return _calActive; }

  bool     isActive(uint8_t i) const    { return i < TOUCH_COUNT ? _active[i] : false; }
  uint16_t getRaw(uint8_t i) const      { return i < TOUCH_COUNT ? _rawFilt[i] : 0; }
  uint16_t getBase(uint8_t i) const     { return i < TOUCH_COUNT ? (uint16_t)_baseline[i] : 0; }
  uint8_t  getIntensity(uint8_t i)const { return i < TOUCH_COUNT ? _intensity[i] : 0; }
  uint16_t getPressThr(uint8_t i) const;

private:
  const RobotConfig* _cfg = nullptr;

  // Raw filtering & adaptive baseline
  uint16_t _hist[TOUCH_COUNT][3];
  uint8_t  _histPos = 0;
  uint16_t _rawFilt[TOUCH_COUNT];
  float    _baseline[TOUCH_COUNT];
  uint8_t  _intensity[TOUCH_COUNT];

  // Debounce & state
  bool          _active[TOUCH_COUNT];
  bool          _candState[TOUCH_COUNT];
  uint8_t       _candCount[TOUCH_COUNT];
  unsigned long _pressStart[TOUCH_COUNT];
  bool          _longSent[TOUCH_COUNT];
  bool          _deepSent[TOUCH_COUNT];
  unsigned long _lastAnyTouchMs = 0;

  // Tap & poke tracking
  uint8_t       _tapCount[TOUCH_COUNT];
  unsigned long _tapDeadline[TOUCH_COUNT];
  float         _pokeScore[TOUCH_COUNT];

  // Chords & Swipes
  bool          _pinchLatched = false;
  bool          _hugLatched   = false;
  uint8_t       _swipeHist[4];
  unsigned long _swipeTs[4];
  uint8_t       _swipeLen = 0;
  unsigned long _lastSwipeMs = 0;

  // Non-blocking calibration
  bool     _calActive = false;
  uint8_t  _calStep   = 0;
  uint32_t _calSum[TOUCH_COUNT];

  // Gesture output ring buffer
  static const int G_CAP = 16;
  TouchGesture _gBuf[G_CAP];
  uint8_t _gHead = 0;
  uint8_t _gLen  = 0;

  void pushGesture(TouchGestureType t, uint8_t plate, uint16_t holdMs = 0);
  uint16_t median3(uint16_t a, uint16_t b, uint16_t c) const;
  void recordSwipeSample(uint8_t plate, unsigned long now);
};

extern TouchDsp touchDsp;
