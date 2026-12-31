#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Slew-Limited TB6612 Motor Physics & Safety Controller
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

class MotionEngine {
public:
  void begin(const RobotConfig* cfg);
  void tick10ms(unsigned long now);

  void setManualDrive(int x, int y);
  void setMicroTank(int8_t leftPct, int8_t rightPct, uint16_t durMs); // Safe 15-30cm autonomous pulse
  void stopAll();
  void forcePinsLowForSleep();

  bool    isManualDriving() const { return _manualDriving; }
  bool    isMicroActive()   const { return _microActive; }
  int8_t  getLeftCmd()      const { return _chA.curCmd; }
  int8_t  getRightCmd()     const { return _chB.curCmd; }
  uint8_t getLeftPwm()      const { return _chA.outPwm; }
  uint8_t getRightPwm()     const { return _chB.outPwm; }

private:
  struct Channel {
    uint8_t pwmPin;
    uint8_t in1;
    uint8_t in2;
    int8_t  targetCmd;
    int8_t  curCmd;
    int8_t  dirSign;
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
  bool          _microActive   = false;
  unsigned long _microUntilMs  = 0;

  void updateChannel(Channel& ch, uint8_t minPwm, int8_t trimPct, unsigned long now);
  void applyHardware(Channel& ch, int8_t logicalSign, uint8_t pwm);
};

extern MotionEngine motion;
