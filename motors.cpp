#include "motors.h"
#include "personality.h"
#include "config.h"
#include <Arduino.h>

MotorDir motorAState = STOPPED;
MotorDir motorBState = STOPPED;
uint8_t  motorASpeed = 0;
uint8_t  motorBSpeed = 0;
bool     invertMotorLogic = true;
bool     isUserDriving    = false;
int      joyX = 0, joyY = 0;

// External from other modules
extern bool screensaverActive;
extern bool d4WiggleActive;

String dirToString(MotorDir d) {
  switch (d) {
    case FORWARD: return "FWD";
    case REVERSE: return "REV";
    default:      return "STOP";
  }
}

static MotorDir mapLogicalDir(MotorDir d) {
  if (!invertMotorLogic) return d;
  if (d == FORWARD) return REVERSE;
  if (d == REVERSE) return FORWARD;
  return STOPPED;
}

static void setMotorRaw(uint8_t pwmPin, uint8_t in1, uint8_t in2, MotorDir d, uint8_t s) {
  if (d == STOPPED) {
    digitalWrite(in1, LOW);
    digitalWrite(in2, LOW);
    ledcWrite(pwmPin, 0);
    return;
  }
  digitalWrite(in1, d == FORWARD ? HIGH : LOW);
  digitalWrite(in2, d == REVERSE ? HIGH : LOW);
  ledcWrite(pwmPin, s);
}

void motorsBegin() {
  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);
  ledcAttach(PWMA, 2000, 8);
  ledcAttach(PWMB, 2000, 8);
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);
  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, LOW);
  ledcWrite(PWMA, 0);
  ledcWrite(PWMB, 0);
}

void setMotorA(MotorDir d, uint8_t s) {
  motorAState = d;
  motorASpeed = s;
  setMotorRaw(PWMA, AIN1, AIN2, mapLogicalDir(d), s);
}

void setMotorB(MotorDir d, uint8_t s) {
  motorBState = d;
  motorBSpeed = s;
  setMotorRaw(PWMB, BIN1, BIN2, mapLogicalDir(d), s);
}

void stopMotors() {
  motorAState = STOPPED;
  motorBState = STOPPED;
  motorASpeed = 0;
  motorBSpeed = 0;
  joyX = 0;
  joyY = 0;
  isUserDriving = false;
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);
  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, LOW);
  ledcWrite(PWMA, 0);
  ledcWrite(PWMB, 0);
  soul.currentAutoAction = Personality::AUTO_NONE;
}

void setTankDrive(int x, int y) {
  x = clampI(x, -100, 100);
  y = clampI(y, -100, 100);
  joyX = x;
  joyY = y;
  isUserDriving = (abs(x) > 10 || abs(y) > 10);
  int L = clampI(y + x, -100, 100);
  int R = clampI(y - x, -100, 100);
  auto go = [](int v, void (*fn)(MotorDir, uint8_t)) {
    if (v > 10)       fn(FORWARD, map(abs(v), 0, 100, 0, 255));
    else if (v < -10) fn(REVERSE, map(abs(v), 0, 100, 0, 255));
    else              fn(STOPPED, 0);
  };
  go(L, setMotorA);
  go(R, setMotorB);
}

// Map learner output index → AutoAction and execute
void startAutoActionFromBias(int preferred) {
  if (isUserDriving || soul.isSleeping) return;

  Personality::AutoAction a = Personality::AUTO_NONE;
  switch (preferred) {
    case 0: a = Personality::AUTO_WANDER;  break;
    case 1: a = Personality::AUTO_SPIN;    break;
    case 2: a = Personality::AUTO_NUDGE;   break;
    case 3: a = Personality::AUTO_DANCE;   break;
    case 4: a = Personality::AUTO_EXPLORE; break;
    case 5: a = Personality::RETREAT;      break;
    default: a = Personality::AUTO_NONE;   break;
  }

  // Fall back to mood-based if learner is neutral
  if (a == Personality::AUTO_NONE) {
    float r = (float)random(100) / 100.0f;
    switch (soul.currentMood) {
      case Personality::MOOD_EUPHORIC:  a = r < 0.4f ? Personality::AUTO_DANCE : (r < 0.7f ? Personality::AUTO_SPIN : Personality::AUTO_WANDER); break;
      case Personality::MOOD_HAPPY:     a = r < 0.3f ? Personality::AUTO_DANCE : (r < 0.6f ? Personality::AUTO_WANDER : Personality::AUTO_NUDGE); break;
      case Personality::MOOD_PLAYFUL:   a = r < 0.3f ? Personality::AUTO_SPIN  : (r < 0.6f ? Personality::AUTO_DANCE  : Personality::AUTO_NUDGE); break;
      case Personality::MOOD_CURIOUS:   a = r < 0.5f ? Personality::AUTO_EXPLORE : (r < 0.8f ? Personality::AUTO_WANDER : Personality::AUTO_NUDGE); break;
      case Personality::MOOD_CALM:
      case Personality::MOOD_CONTENT:  a = r < 0.6f ? Personality::AUTO_NUDGE : Personality::AUTO_WANDER; break;
      case Personality::MOOD_BORED:     a = r < 0.4f ? Personality::AUTO_SPIN  : (r < 0.7f ? Personality::AUTO_EXPLORE : Personality::AUTO_PACE); break;
      case Personality::MOOD_LONELY:    a = r < 0.5f ? Personality::AUTO_PACE  : Personality::AUTO_WANDER; break;
      case Personality::MOOD_ANGRY:
      case Personality::MOOD_JEALOUS:  a = r < 0.5f ? Personality::AUTO_SPIN  : Personality::AUTO_PACE; break;
      case Personality::MOOD_SCARED:    a = Personality::RETREAT; break;
      case Personality::MOOD_SAD:       a = r < 0.5f ? Personality::AUTO_NUDGE : Personality::AUTO_PACE; break;
      default:                          a = r < 0.5f ? Personality::AUTO_NUDGE : Personality::AUTO_NONE; break;
    }
  }

  soul.currentAutoAction = a;
  switch (a) {
    case Personality::AUTO_WANDER:
      if (random(2)) setMotorA(FORWARD, 120); else setMotorA(REVERSE, 120);
      if (random(2)) setMotorB(FORWARD, 120); else setMotorB(REVERSE, 120);
      soul.autoActionUntil = millis() + random(500, 1500);
      break;
    case Personality::AUTO_SPIN:
      setMotorA(FORWARD, 160); setMotorB(REVERSE, 160);
      soul.autoActionUntil = millis() + random(400, 1000);
      break;
    case Personality::AUTO_NUDGE:
      setMotorA(FORWARD, 80); setMotorB(FORWARD, 80);
      soul.autoActionUntil = millis() + random(200, 500);
      break;
    case Personality::AUTO_DANCE: {
      bool L = random(2);
      setMotorA(L ? FORWARD : REVERSE, 200);
      setMotorB(L ? REVERSE : FORWARD, 100);
      soul.autoActionUntil = millis() + random(300, 800);
      break;
    }
    case Personality::AUTO_EXPLORE:
      setMotorA(FORWARD, 100); setMotorB(FORWARD, 100);
      soul.autoActionUntil = millis() + random(800, 2000);
      break;
    case Personality::RETREAT:
      setMotorA(REVERSE, 180); setMotorB(REVERSE, 180);
      soul.autoActionUntil = millis() + random(500, 1000);
      break;
    case Personality::AUTO_PACE:
      if (random(2)) { setMotorA(FORWARD, 100); setMotorB(FORWARD, 100); }
      else           { setMotorA(REVERSE, 100); setMotorB(REVERSE, 100); }
      soul.autoActionUntil = millis() + random(500, 1200);
      break;
    default:
      stopMotors();
      soul.autoActionUntil = millis() + 3000;
      break;
  }
}

void updateAutoMovement() {
  if (screensaverActive || isUserDriving || soul.isSleeping || d4WiggleActive) return;
  if (soul.currentAutoAction != Personality::AUTO_NONE) {
    if (millis() >= soul.autoActionUntil) {
      stopMotors();
      soul.nextAutoAction = millis() + random(2000, 8000);
    }
    return;
  }
  if (millis() >= soul.nextAutoAction) {
    // Learner bias is applied inside startAutoActionFromBias when preferred >= 0
    // Here we just decide whether to act; the preferred action comes from learner
    float chance = soul.boredom * 0.4f + soul.curiosity * 0.3f + soul.energy * 0.3f;
    if ((float)random(100) / 100.0f < chance) {
      // preferred = -1 → pure mood-based fallback
      startAutoActionFromBias(-1);
    }
    int iv = max(2000, (int)(5000 - chance * 3000));
    soul.nextAutoAction = millis() + random(iv, iv + 5000);
  }
}
