#include "motion_engine.h"
#include <stdlib.h>
#ifdef ESP32
#include <driver/gpio.h>
#endif

MotionEngine motion;

#ifdef ESP32
static const gpio_num_t MOTOR_PINS[] = {
  (gpio_num_t)PWMA_PIN, (gpio_num_t)AIN1_PIN, (gpio_num_t)AIN2_PIN,
  (gpio_num_t)PWMB_PIN, (gpio_num_t)BIN1_PIN, (gpio_num_t)BIN2_PIN
};
#endif

void MotionEngine::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  _chA = { PWMA_PIN, AIN1_PIN, AIN2_PIN, 0, 0, 0, 0, 0, 0, true };
  _chB = { PWMB_PIN, BIN1_PIN, BIN2_PIN, 0, 0, 0, 0, 0, 0, true };

#ifdef ESP32
  gpio_deep_sleep_hold_dis();
  for (size_t i = 0; i < sizeof(MOTOR_PINS) / sizeof(MOTOR_PINS[0]); i++) {
    gpio_hold_dis(MOTOR_PINS[i]);
  }
#endif

  pinMode(AIN1_PIN, OUTPUT); pinMode(AIN2_PIN, OUTPUT);
  pinMode(BIN1_PIN, OUTPUT); pinMode(BIN2_PIN, OUTPUT);
  digitalWrite(AIN1_PIN, LOW); digitalWrite(AIN2_PIN, LOW);
  digitalWrite(BIN1_PIN, LOW); digitalWrite(BIN2_PIN, LOW);

  ledcAttach(PWMA_PIN, 1000, 8);
  ledcAttach(PWMB_PIN, 1000, 8);
  ledcWrite(PWMA_PIN, 0);
  ledcWrite(PWMB_PIN, 0);
}

void MotionEngine::applyHardware(Channel& ch, int8_t logicalSign, uint8_t pwm) {
  int8_t s = (_cfg && _cfg->invertMotors) ? -logicalSign : logicalSign;
  if (s == 0 || pwm == 0) {
    digitalWrite(ch.in1, LOW);
    digitalWrite(ch.in2, LOW);
    ledcWrite(ch.pwmPin, 0);
    ch.outPwm = 0;
  } else if (s > 0) {
    digitalWrite(ch.in1, HIGH);
    digitalWrite(ch.in2, LOW);
    ledcWrite(ch.pwmPin, pwm);
    ch.outPwm = pwm;
  } else {
    digitalWrite(ch.in1, LOW);
    digitalWrite(ch.in2, HIGH);
    ledcWrite(ch.pwmPin, pwm);
    ch.outPwm = pwm;
  }
}

void MotionEngine::setManualDrive(int x, int y) {
  int maxSpd = _cfg ? clampI(_cfg->maxSpeedPct, 30, 100) : 90;
  // Flip both axes so joystick matches physical robot orientation
  x = -clampI(x, -100, 100);
  y = -clampI(y, -100, 100);
  if (abs(x) < 6 && abs(y) < 6) {
    stopAll();
    return;
  }
  _microActive = false;
  int left  = clampI(y + x, -100, 100);
  int right = clampI(y - x, -100, 100);
  _chA.targetCmd = (int8_t)((left  * maxSpd) / 100);
  _chB.targetCmd = (int8_t)((right * maxSpd) / 100);
  _manualDriving = true;
  _lastManualMs  = millis();
}

void MotionEngine::setMicroTank(int8_t leftPct, int8_t rightPct, uint16_t durMs) {
  if (_manualDriving) return;
  // Safety cap: gentle tank micro-pulse so robot stays inside a 15-30 cm box!
  int8_t l = (int8_t)clampI(-leftPct, -28, 28);
  int8_t r = (int8_t)clampI(-rightPct, -28, 28);
  _chA.targetCmd = l;
  _chB.targetCmd = r;
  _microActive = true;
  _microUntilMs = millis() + (uint32_t)clampI(durMs, 80, 320);
}

void MotionEngine::stopAll() {
  _manualDriving = false;
  _microActive = false;
  _chA.targetCmd = 0;
  _chB.targetCmd = 0;
  _chA.curCmd = 0;
  _chB.curCmd = 0;
  _chA.dirSign = 0;
  _chB.dirSign = 0;
  _chA.kickUntil = 0;
  _chB.kickUntil = 0;
  _chA.wasStopped = true;
  _chB.wasStopped = true;
  applyHardware(_chA, 0, 0);
  applyHardware(_chB, 0, 0);
}

void MotionEngine::forcePinsLowForSleep() {
  stopAll();
  ledcWrite(PWMA_PIN, 0);
  ledcWrite(PWMB_PIN, 0);
#ifdef ESP32
  ledcDetach(PWMA_PIN);
  ledcDetach(PWMB_PIN);
  pinMode(PWMA_PIN, OUTPUT);
  pinMode(PWMB_PIN, OUTPUT);
#endif
  digitalWrite(PWMA_PIN, LOW);
  digitalWrite(PWMB_PIN, LOW);
  digitalWrite(AIN1_PIN, LOW); digitalWrite(AIN2_PIN, LOW);
  digitalWrite(BIN1_PIN, LOW); digitalWrite(BIN2_PIN, LOW);
#ifdef ESP32
  for (size_t i = 0; i < sizeof(MOTOR_PINS) / sizeof(MOTOR_PINS[0]); i++) {
    gpio_hold_en(MOTOR_PINS[i]);
  }
  gpio_deep_sleep_hold_en();
#endif
}

void MotionEngine::updateChannel(Channel& ch, uint8_t minPwm, int8_t trimPct, unsigned long now) {
  if (!timeReached((uint32_t)now, (uint32_t)ch.revCoastUntil)) {
    applyHardware(ch, 0, 0);
    return;
  }

  int diff = (int)ch.targetCmd - (int)ch.curCmd;
  if (abs(diff) <= MOTOR_SLEW_STEP) ch.curCmd = ch.targetCmd;
  else ch.curCmd += (diff > 0) ? MOTOR_SLEW_STEP : -MOTOR_SLEW_STEP;

  if (abs(ch.curCmd) < 4) {
    ch.curCmd = 0;
    ch.dirSign = 0;
    ch.wasStopped = true;
    applyHardware(ch, 0, 0);
    return;
  }

  int8_t wantSign = (ch.curCmd > 0) ? 1 : -1;
  if (ch.dirSign != 0 && wantSign != ch.dirSign) {
    ch.dirSign = 0;
    ch.curCmd = 0;
    ch.wasStopped = true;
    ch.revCoastUntil = now + MOTOR_REV_DEAD_MS;
    applyHardware(ch, 0, 0);
    return;
  }

  if (ch.wasStopped) {
    ch.wasStopped = false;
    ch.kickUntil = now + MOTOR_KICK_MS;
  }
  ch.dirSign = wantSign;

  int mag = abs(ch.curCmd);
  int adj = clampI(mag + trimPct, 1, 100);
  uint32_t pwm = !timeReached((uint32_t)now, (uint32_t)ch.kickUntil)
    ? (uint32_t)clampI(minPwm + 55, 80, 255)
    : (uint32_t)map(adj, 1, 100, clampI(minPwm, 0, 140), 255);
  applyHardware(ch, wantSign, (uint8_t)pwm);
}

void MotionEngine::tick10ms(unsigned long now) {
  if (_manualDriving && (elapsedMs((uint32_t)now, (uint32_t)_lastManualMs) > JOYSTICK_DEADMAN_MS)) {
    stopAll();
    return;
  }
  if (_microActive && timeReached((uint32_t)now, (uint32_t)_microUntilMs)) {
    stopAll();
    return;
  }
  uint8_t minA = _cfg ? _cfg->motorMinPwmA : 55;
  uint8_t minB = _cfg ? _cfg->motorMinPwmB : 55;
  int8_t  trA  = _cfg ? _cfg->motorTrimA   : 0;
  int8_t  trB  = _cfg ? _cfg->motorTrimB   : 0;
  updateChannel(_chA, minA, trA, now);
  updateChannel(_chB, minB, trB, now);
}
