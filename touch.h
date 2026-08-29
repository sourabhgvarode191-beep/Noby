#pragma once

#include "config.h"
#include <Arduino.h>

// ================================================================
//  Capacitive touch sensing + calibration
// ================================================================

extern int  touchThreshold[TOUCH_COUNT];
extern int  touchBaseline[TOUCH_COUNT];
extern bool touchCalibrated;
extern bool touchState[TOUCH_COUNT];
extern int  touchRawValues[TOUCH_COUNT];
extern unsigned long touchHoldStart[TOUCH_COUNT];
extern uint16_t touchCount[TOUCH_COUNT];
extern bool dualAngryEscapeTriggered;

// D4 wiggle state
extern bool d4WiggleActive;
extern bool d4CalmMode;
extern unsigned long eyeForceLookUntil;

void calibrateTouch();
void scanTouches();
void updateD4Wiggle();
void touchBegin();
