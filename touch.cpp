#include "touch.h"
#include "personality.h"
#include "motors.h"
#include "face.h"
#include "learner.h"
#include "memory_store.h"
#include "config.h"
#include <Arduino.h>


// Single definition of the pin array (declared extern in config.h)
const uint8_t TOUCH_PINS[TOUCH_COUNT] = {15, 33, 32, 4};

// Buzzer helpers (defined in main or a small util)
void beep(unsigned int freq = 2200, unsigned int ms = 120);
void playHappySound();
void playAngrySound();
void playLoveSound();
void playSurprisedSound();
void playScaredSound();

// LED
extern bool pinkLedState;
extern bool pinkLedAutoOff;
extern unsigned long lastPinkLedOff;
void applyLeds();

int  touchThreshold[TOUCH_COUNT] = {30, 30, 30, 30};
int  touchBaseline[TOUCH_COUNT]  = {50, 50, 50, 50};
bool touchCalibrated = false;
bool touchState[TOUCH_COUNT] = {false};
bool lastTouchRead[TOUCH_COUNT] = {false};
unsigned long lastTouchChangeAt[TOUCH_COUNT] = {0};
int  touchRawValues[TOUCH_COUNT] = {0};
unsigned long touchHoldStart[TOUCH_COUNT] = {0};
unsigned long totalTouchTime[TOUCH_COUNT] = {0};
uint16_t touchCount[TOUCH_COUNT] = {0};
bool dualAngryEscapeTriggered = false;

bool d4WiggleActive = false;
unsigned long d4WiggleNextSwap = 0;
bool d4WiggleSwapState = false;
bool d4CalmMode = false;
unsigned long d4LastTapTime = 0;
unsigned long eyeForceLookUntil = 0;

static unsigned long lastTouchScan = 0;

void touchBegin() {
  // pins are touch-capable by default on ESP32
}

void calibrateTouch() {
  Serial.println("\n=== Calibrating Touch — DO NOT TOUCH ===");
  for (int i = 0; i < 3; i++) {
    digitalWrite(STATUS_LED_PIN, HIGH); delay(200);
    digitalWrite(STATUS_LED_PIN, LOW);  delay(200);
  }
  long sums[TOUCH_COUNT] = {0};
  for (int r = 0; r < 50; r++) {
    for (uint8_t i = 0; i < TOUCH_COUNT; i++) sums[i] += touchRead(TOUCH_PINS[i]);
    delay(10);
  }
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    touchBaseline[i]  = sums[i] / 50;
    touchThreshold[i] = (touchBaseline[i] * 60) / 100;
    Serial.printf("  D%d  base=%d  thr=%d\n", TOUCH_PINS[i], touchBaseline[i], touchThreshold[i]);
  }
  touchCalibrated = true;
  Serial.println("=== Calibration Done ===\n");
  for (int i = 0; i < 2; i++) {
    digitalWrite(STATUS_LED_PIN, HIGH); delay(100);
    digitalWrite(STATUS_LED_PIN, LOW);  delay(100);
  }
}

static void recordInteraction(uint8_t touchMask, int8_t action, float reward) {
  Event e;
  e.timestamp = millis();
  e.touchMask = touchMask;
  e.mood = (uint8_t)soul.currentMood;
  e.action = action;
  e.rewardQ = (int8_t)constrain((int)(reward * 100.0f), -128, 127);
  memory.pushEvent(e);

  // Online learner update
  float feats[LEARNER_INPUT_DIM];
  float intensity = memory.recentTouchIntensity();
  bool moving = (motorAState != STOPPED || motorBState != STOPPED);
  learner.buildFeatures(feats, intensity, millis() - soul.lastInteractionTime, moving, memory.recentDualTouchRate(), memory.recentLongPetRate());
  if (action >= 0) {
    learner.train(feats, action, reward);
  }
}

void onTouch(uint8_t idx) {
  unsigned long now = millis();
  soul.lastInteractionTime = now;
  wakeScreensaver();
  soul.totalInteractions++;
  soul.wasPetRecently = true;
  touchHoldStart[idx] = now;
  touchCount[idx]++;

  uint8_t mask = (1 << idx);
  int preferred = -1;

  switch (idx) {
    case 0: // HAPPY touch (D15)
      soul.happiness  = clampF(soul.happiness + 0.15f, 0, 1);
      soul.anger      = clampF(soul.anger - 0.10f, 0, 1);
      soul.loneliness = clampF(soul.loneliness - 0.15f, 0, 1);
      soul.boredom    = clampF(soul.boredom - 0.10f, 0, 1);
      if (soul.currentMood == Personality::MOOD_ANGRY) {
        setFace(FACE_POUT, 1500); beep(800, 100); delay(200); beep(1200, 80);
      } else if (soul.currentMood == Personality::MOOD_SCARED) {
        setFace(FACE_CUTE, 2000); beep(1500, 80); delay(100); beep(2000, 120);
      } else if (soul.happiness > 0.8f) {
        setFace(FACE_EXCITED, 3000); playHappySound();
      } else {
        setFace(FACE_HAPPY, 2500); playHappySound();
      }
      recordInteraction(mask, 2 /*nudge*/, 0.6f);  // positive
      break;

    case 1: // D33 — eyes glance left
      {
        int raw2 = touchRead(TOUCH_PINS[2]);
        if (raw2 < touchThreshold[2]) break;
        soul.eyeTargetX = -1.0f;
        soul.eyeTargetY = -0.3f;
        eyeForceLookUntil = now + 1200;
      }
      break;

    case 2: // D32 — eyes glance right
      {
        int raw1 = touchRead(TOUCH_PINS[1]);
        if (raw1 < touchThreshold[1]) break;
        soul.eyeTargetX = 1.0f;
        soul.eyeTargetY = -0.3f;
        eyeForceLookUntil = now + 1200;
      }
      break;

    case 3: // D4 — Excited wiggle
      d4CalmMode = false;
      d4WiggleActive = true;
      d4WiggleSwapState = false;
      d4WiggleNextSwap = now + 500;
      d4LastTapTime = now;
      if (faceEmotion != FACE_EXCITED) {
        setFace(FACE_EXCITED, 60000);
      } else {
        emotionUntil = now + 60000;
      }
      if (!isUserDriving) {
        setMotorA(FORWARD, D4_WIGGLE_SPEED);
        setMotorB(REVERSE, D4_WIGGLE_SPEED);
      }
      recordInteraction(mask, 1 /*spin*/, 0.4f);
      break;
  }
  pinkLedState = true;
  pinkLedAutoOff = true;
  lastPinkLedOff = millis() + 500;
  applyLeds();
}

void onTouchRelease(uint8_t idx) {
  wakeScreensaver();
  soul.lastInteractionTime = millis();
  unsigned long held = millis() - touchHoldStart[idx];
  totalTouchTime[idx] += held;
  soul.lastPettingSession = held;

  if (held > 2000) {
    soul.affection = clampF(soul.affection + 0.10f, 0, 1);
    soul.happiness = clampF(soul.happiness + 0.10f, 0, 1);
    if (held > 4000) {
      setFace(FACE_LOVE, 3000);
      playLoveSound();
      recordInteraction(1 << idx, 2, 0.9f);  // strong positive
    }
  }
  // Only mild annoyance if poked very rapidly many times (was >5 — too aggressive)
  if (touchCount[idx] > 12 && held < 3000) {
    soul.anger = clampF(soul.anger + 0.05f, 0, 1);
    recordInteraction(1 << idx, 5 /*retreat*/, -0.25f);
  }
}

void scanTouches() {
  if (millis() - lastTouchScan < 30) return;
  lastTouchScan = millis();
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    int raw = touchRead(TOUCH_PINS[i]);
    touchRawValues[i] = raw;
    bool t = (raw < touchThreshold[i]);
    if (t != lastTouchRead[i]) {
      lastTouchRead[i] = t;
      lastTouchChangeAt[i] = millis();
    }
    if ((millis() - lastTouchChangeAt[i]) > TOUCH_DEBOUNCE_MS) {
      if (t != touchState[i]) {
        touchState[i] = t;
        t ? onTouch(i) : onTouchRelease(i);
      }
    }
    if (touchState[i]) totalTouchTime[i] += 30;
  }

  // Dual-touch angry escape
  if (touchState[1] && touchState[2]) {
    if (!dualAngryEscapeTriggered) {
      dualAngryEscapeTriggered = true;
      soul.lastInteractionTime = millis();
      wakeScreensaver();
      soul.totalInteractions++;
      soul.anger     = clampF(soul.anger + 0.5f, 0, 1);
      soul.fear      = clampF(soul.fear + 0.3f, 0, 1);
      soul.happiness = clampF(soul.happiness - 0.3f, 0, 1);
      setFace(FACE_ANGRY, 3000);
      playAngrySound();
      setMotorA(REVERSE, 255);
      setMotorB(REVERSE, 255);
      soul.currentAutoAction = Personality::RETREAT;
      soul.autoActionUntil = millis() + 1500;
      pinkLedState = true;
      pinkLedAutoOff = true;
      lastPinkLedOff = millis() + 1000;
      applyLeds();
      recordInteraction(0x06, 5 /*retreat*/, -0.8f);
      Serial.println("[SOUL] AHHH! BOTH SIDES!! GET AWAY FROM ME!!");
    }
  } else {
    dualAngryEscapeTriggered = false;
  }
}

void updateD4Wiggle() {
  if (screensaverActive || soul.isSleeping) {
    if (d4WiggleActive) {
      d4WiggleActive = false;
      if (!isUserDriving) {
        setMotorA(STOPPED, 0);
        setMotorB(STOPPED, 0);
      }
    }
    return;
  }

  unsigned long now = millis();
  bool touched = touchState[3];
  unsigned long heldFor = touched ? (now - touchHoldStart[3]) : 0;

  if (touched && heldFor >= D4_HOLD_CALM_MS) {
    if (d4WiggleActive) {
      d4WiggleActive = false;
      d4CalmMode = true;
      if (!isUserDriving) {
        setMotorA(STOPPED, 0);
        setMotorB(STOPPED, 0);
      }
      setFace(FACE_NEUTRAL, 60000);
    }
    return;
  }

  if (d4CalmMode) {
    if (!touched) d4CalmMode = false;
    return;
  }

  if (d4WiggleActive) {
    if (!touched && (now - d4LastTapTime > D4_WIGGLE_GRACE_MS)) {
      d4WiggleActive = false;
      if (!isUserDriving) {
        setMotorA(STOPPED, 0);
        setMotorB(STOPPED, 0);
      }
      return;
    }
    if (emotionUntil < now + 5000) emotionUntil = now + 60000;
    if (!isUserDriving) {
      if (now >= d4WiggleNextSwap) {
        d4WiggleSwapState = !d4WiggleSwapState;
        d4WiggleNextSwap = now + 500;
        if (d4WiggleSwapState) {
          setMotorA(REVERSE, D4_WIGGLE_SPEED);
          setMotorB(FORWARD, D4_WIGGLE_SPEED);
        } else {
          setMotorA(FORWARD, D4_WIGGLE_SPEED);
          setMotorB(REVERSE, D4_WIGGLE_SPEED);
        }
      }
    }
  }
}
