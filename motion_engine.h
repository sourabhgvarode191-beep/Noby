#pragma once

// ============================================================================
//  NobyOS 2.0 — Slew-Limited Motor Physics & Keyframe Choreography Engine
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

enum BuiltinSeq : uint8_t {
  SEQ_NONE = 0,
  SEQ_WIGGLE,
  SEQ_DANCE,
  SEQ_CURIOUS_SCAN,
  SEQ_NUDGE,
  SEQ_SPIN,
  SEQ_PURR,
  SEQ_RETREAT,
  SEQ_SHAKE_NO,
  SEQ_EXPLORE_ARC
};

class MotionEngine {
public:
  void begin(const RobotConfig* cfg);
  void tick10ms(unsigned long now);

  // Manual joystick / tank control
  void setManualDrive(int x, int y);
  void setTimedTank(int8_t leftPct, int8_t rightPct, uint16_t durMs);
  void stopAll();

  // Sequences & LittleFS Macros
  void startBuiltin(BuiltinSeq seq);
  void startMacro(const MacroDef& def, bool forceLoop = false);
  bool isSequenceActive() const { return _seqActive; }
  bool isManualDriving()  const { return _manualDriving; }
  const char* activeMacroName() const { return _seqActive ? _activeMacro.name : ""; }

  // Emits newly started macro steps so Brain/OLED/Audio react cleanly
  bool popStartedStep(MacroStep& out);

  // Telemetry
  int8_t  getLeftCmd()  const { return _chA.curCmd; }
  int8_t  getRightCmd() const { return _chB.curCmd; }
  uint8_t getLeftPwm()  const { return _chA.outPwm; }
  uint8_t getRightPwm() const { return _chB.outPwm; }
  bool    isMoving()    const { return _chA.outPwm > 0 || _chB.outPwm > 0; }

private:
  struct Channel {
    uint8_t pwmPin;
    uint8_t in1;
    uint8_t in2;
    int8_t  targetCmd;
    int8_t  curCmd;
    int8_t  dirSign;        // -1, 0, +1
    uint8_t outPwm;
    unsigned long revCoastUntil;
    unsigned long kickUntil;
    bool    wasStopped;
  };

  const RobotConfig* _cfg = nullptr;
  Channel _chA;
  Channel _chB;

  bool          _manualDriving = false;
  unsigned long _lastManualMs  = 0;

  bool          _timedActive = false;
  unsigned long _timedUntil  = 0;

  bool          _seqActive = false;
  MacroDef      _activeMacro;
  uint8_t       _seqIdx = 0;
  unsigned long _seqStepUntil = 0;
  bool          _hasPendingStep = false;
  MacroStep     _pendingStep;

  void updateChannel(Channel& ch, uint8_t minPwm, int8_t trimPct, unsigned long now);
  void applyHardware(Channel& ch, int8_t logicalSign, uint8_t pwm);
  void enterStep(uint8_t idx, unsigned long now);
};

extern MotionEngine motion;
