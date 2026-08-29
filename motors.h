#pragma once

#include "config.h"
#include <Arduino.h>

// ================================================================
//  Motor control
// ================================================================

enum MotorDir { STOPPED, FORWARD, REVERSE };

extern MotorDir motorAState;
extern MotorDir motorBState;
extern uint8_t  motorASpeed;
extern uint8_t  motorBSpeed;
extern bool     invertMotorLogic;
extern bool     isUserDriving;
extern int      joyX, joyY;

String dirToString(MotorDir d);

void motorsBegin();
void setMotorA(MotorDir d, uint8_t s = 180);
void setMotorB(MotorDir d, uint8_t s = 180);
void stopMotors();
void setTankDrive(int x, int y);

// Autonomous helpers (called from learner / auto-movement)
void startAutoActionFromBias(int preferredAction);  // 0..5 maps to AutoAction
void updateAutoMovement();
