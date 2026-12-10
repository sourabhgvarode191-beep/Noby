#include "motion_engine.h"
#include <string.h>

MotionEngine motion;

void MotionEngine::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  _chA = { PWMA_PIN, AIN1_PIN, AIN2_PIN, 0, 0, 0, 0, 0, 0, true };
  _chB = { PWMB_PIN, BIN1_PIN, BIN2_PIN, 0, 0, 0, 0, 0, 0, true };

  pinMode(AIN1_PIN, OUTPUT);
  pinMode(AIN2_PIN, OUTPUT);
  pinMode(BIN1_PIN, OUTPUT);
  pinMode(BIN2_PIN, OUTPUT);

  ledcAttach(PWMA_PIN, 2000, 8);
  ledcAttach(PWMB_PIN, 2000, 8);
  stopAll();
}

void MotionEngine::applyHardware(Channel& ch, int8_t logicalSign, uint8_t pwm) {
  ch.outPwm = pwm;
  if (logicalSign == 0 || pwm == 0) {
    digitalWrite(ch.in1, LOW);
    digitalWrite(ch.in2, LOW);
    ledcWrite(ch.pwmPin, 0);
    ch.outPwm = 0;
    return;
  }
  bool inv = _cfg ? _cfg->invertMotors : true;
  bool fwd = (logicalSign > 0) ^ inv;
  digitalWrite(ch.in1, fwd ? HIGH : LOW);
  digitalWrite(ch.in2, fwd ? LOW : HIGH);
  ledcWrite(ch.pwmPin, pwm);
}

void MotionEngine::updateChannel(Channel& ch, uint8_t minPwm, int8_t trimPct, unsigned long now) {
  if (now < ch.revCoastUntil) {
    ch.curCmd = 0;
    applyHardware(ch, 0, 0);
    ch.wasStopped = true;
    return;
  }

  int tgt = clampI(ch.targetCmd, -100, 100);
  int cur = ch.curCmd;

  // Detect direction reversal across zero
  if ((cur > 0 && tgt < 0) || (cur < 0 && tgt > 0)) {
    tgt = 0;
  }

  if (cur < tgt)      cur = min(tgt, cur + MOTOR_SLEW_STEP);
  else if (cur > tgt) cur = max(tgt, cur - MOTOR_SLEW_STEP);

  if (cur == 0 && ((ch.dirSign > 0 && ch.targetCmd < 0) || (ch.dirSign < 0 && ch.targetCmd > 0))) {
    ch.revCoastUntil = now + MOTOR_REV_DEAD_MS;
    ch.dirSign = 0;
    ch.curCmd  = 0;
    applyHardware(ch, 0, 0);
    ch.wasStopped = true;
    return;
  }

  ch.curCmd = (int8_t)cur;
  if (abs(cur) < 4) {
    ch.dirSign = 0;
    ch.wasStopped = true;
    applyHardware(ch, 0, 0);
    return;
  }

  int8_t sign = (cur > 0) ? 1 : -1;
  ch.dirSign = sign;

  // Apply maxSpeed limit and per-wheel trim
  float maxSpd = _cfg ? (float)clampI(_cfg->maxSpeedPct, 25, 100) / 100.0f : 0.95f;
  float trim   = 1.0f + (float)clampI(trimPct, -30, 30) / 100.0f;
  int scaled   = clampI((int)((float)abs(cur) * maxSpd * trim), 1, 100);

  uint8_t minP = (uint8_t)clampI(minPwm, 0, 140);
  uint8_t pwm  = (uint8_t)map(scaled, 1, 100, minP, 255);

  if (ch.wasStopped) {
    ch.wasStopped = false;
    if (abs(cur) < 38) {
      ch.kickUntil = now + MOTOR_KICK_MS;
    }
  }
  if (now < ch.kickUntil) {
    pwm = (uint8_t)max((int)pwm, min(145, (int)minP + 38));
  }

  applyHardware(ch, sign, pwm);
}

void MotionEngine::stopAll() {
  _manualDriving = false;
  _timedActive   = false;
  _seqActive     = false;
  _chA.targetCmd = 0;
  _chB.targetCmd = 0;
  _chA.curCmd    = 0;
  _chB.curCmd    = 0;
  _chA.dirSign   = 0;
  _chB.dirSign   = 0;
  _chA.wasStopped = true;
  _chB.wasStopped = true;
  applyHardware(_chA, 0, 0);
  applyHardware(_chB, 0, 0);
}

void MotionEngine::setManualDrive(int x, int y) {
  x = clampI(x, -100, 100);
  y = clampI(y, -100, 100);

  if (abs(x) <= 8 && abs(y) <= 8) {
    _manualDriving = false;
    _chA.targetCmd = 0;
    _chB.targetCmd = 0;
    return;
  }

  _seqActive     = false;
  _timedActive   = false;
  _manualDriving = true;
  _lastManualMs  = millis();

  _chA.targetCmd = (int8_t)clampI(y + x, -100, 100);
  _chB.targetCmd = (int8_t)clampI(y - x, -100, 100);
}

void MotionEngine::setTimedTank(int8_t leftPct, int8_t rightPct, uint16_t durMs) {
  _manualDriving = false;
  _seqActive     = false;
  _timedActive   = true;
  _timedUntil    = millis() + durMs;
  _chA.targetCmd = (int8_t)clampI(leftPct,  -100, 100);
  _chB.targetCmd = (int8_t)clampI(rightPct, -100, 100);
}

void MotionEngine::enterStep(uint8_t idx, unsigned long now) {
  if (idx >= _activeMacro.stepCount) return;
  _seqIdx = idx;
  const MacroStep& st = _activeMacro.steps[idx];
  _chA.targetCmd = st.left;
  _chB.targetCmd = st.right;
  _seqStepUntil  = now + max((uint16_t)40, st.durMs);
  _pendingStep   = st;
  _hasPendingStep = true;
}

void MotionEngine::startMacro(const MacroDef& def, bool forceLoop) {
  if (def.stepCount == 0) return;
  _manualDriving = false;
  _timedActive   = false;
  _activeMacro   = def;
  if (forceLoop) _activeMacro.loop = true;
  _seqActive = true;
  enterStep(0, millis());
}

bool MotionEngine::popStartedStep(MacroStep& out) {
  if (!_hasPendingStep) return false;
  out = _pendingStep;
  _hasPendingStep = false;
  return true;
}

void MotionEngine::startBuiltin(BuiltinSeq seq) {
  MacroDef m;
  memset(&m, 0, sizeof(m));

  switch (seq) {
    case SEQ_WIGGLE:
      strlcpy(m.name, "wiggle", sizeof(m.name));
      m.stepCount = 4;
      m.steps[0] = {  38, -38, 180, FACE_EXCITED, SND_PLAYFUL, LED_PAT_SPARKLE, "" };
      m.steps[1] = { -38,  38, 180, FACE_EXCITED, SND_NONE,    LED_PAT_SPARKLE, "" };
      m.steps[2] = {  38, -38, 180, FACE_HAPPY,   SND_NONE,    LED_PAT_SPARKLE, "" };
      m.steps[3] = {   0,   0,  80, FACE_HAPPY,   SND_NONE,    LED_PAT_BREATH,  "" };
      break;

    case SEQ_DANCE:
      strlcpy(m.name, "dance", sizeof(m.name));
      m.stepCount = 5;
      m.steps[0] = {  65, -30, 260, FACE_EXCITED, SND_HAPPY,   LED_PAT_SPARKLE, "Dance!" };
      m.steps[1] = { -30,  65, 260, FACE_HAPPY,   SND_NONE,    LED_PAT_SPARKLE, "" };
      m.steps[2] = {  70, -70, 360, FACE_COOL,    SND_PLAYFUL, LED_PAT_SPARKLE, "" };
      m.steps[3] = {  45,  45, 200, FACE_WINK,    SND_NONE,    LED_PAT_HEARTBEAT, "" };
      m.steps[4] = {   0,   0, 120, FACE_HAPPY,   SND_NONE,    LED_PAT_BREATH,  "" };
      break;

    case SEQ_CURIOUS_SCAN:
      strlcpy(m.name, "peek_scan", sizeof(m.name));
      m.stepCount = 5;
      m.steps[0] = { -42,  42, 230, FACE_SUSPICIOUS, SND_CURIOUS, LED_PAT_CALM, "Hmm?" };
      m.steps[1] = {   0,   0, 260, FACE_NEUTRAL,    SND_NONE,    LED_PAT_CALM, "" };
      m.steps[2] = {  42, -42, 420, FACE_AWAKE,      SND_NONE,    LED_PAT_CALM, "" };
      m.steps[3] = {  45,  45, 300, FACE_CUTE,       SND_CLICK,   LED_PAT_CALM, "" };
      m.steps[4] = {   0,   0, 120, FACE_NEUTRAL,    SND_NONE,    LED_PAT_BREATH, "" };
      break;

    case SEQ_NUDGE:
      strlcpy(m.name, "nudge", sizeof(m.name));
      m.stepCount = 3;
      m.steps[0] = {  42,  42, 220, FACE_CUTE,    SND_HAPPY, LED_PAT_HEARTBEAT, "" };
      m.steps[1] = { -30, -30, 180, FACE_HAPPY,   SND_NONE,  LED_PAT_BREATH, "" };
      m.steps[2] = {   0,   0,  80, FACE_NEUTRAL, SND_NONE,  LED_PAT_BREATH, "" };
      break;

    case SEQ_SPIN:
      strlcpy(m.name, "spin", sizeof(m.name));
      m.stepCount = 2;
      m.steps[0] = {  65, -65, (uint16_t)random(420, 760), FACE_EXCITED, SND_PLAYFUL, LED_PAT_SPARKLE, "" };
      m.steps[1] = {   0,   0, 100, FACE_HAPPY,   SND_NONE, LED_PAT_BREATH, "" };
      break;

    case SEQ_PURR:
      strlcpy(m.name, "purr", sizeof(m.name));
      m.stepCount = 6;
      m.steps[0] = {  20, -20, 90,  FACE_LOVE, SND_LOVE, LED_PAT_HEARTBEAT, "Purrr~" };
      m.steps[1] = { -20,  20, 90,  FACE_LOVE, SND_NONE, LED_PAT_HEARTBEAT, "" };
      m.steps[2] = {  20, -20, 90,  FACE_CUTE, SND_NONE, LED_PAT_HEARTBEAT, "" };
      m.steps[3] = { -20,  20, 90,  FACE_CUTE, SND_NONE, LED_PAT_HEARTBEAT, "" };
      m.steps[4] = {  20, -20, 90,  FACE_LOVE, SND_NONE, LED_PAT_HEARTBEAT, "" };
      m.steps[5] = {   0,   0, 100, FACE_LOVE, SND_NONE, LED_PAT_BREATH, "" };
      break;

    case SEQ_RETREAT:
      strlcpy(m.name, "retreat", sizeof(m.name));
      m.stepCount = 2;
      m.steps[0] = { -78, -78, 520, FACE_SCARED, SND_SCARED, LED_PAT_ALERT, "Back off!" };
      m.steps[1] = {   0,   0, 150, FACE_POUT,   SND_NONE,   LED_PAT_BREATH, "" };
      break;

    case SEQ_SHAKE_NO:
      strlcpy(m.name, "shake_no", sizeof(m.name));
      m.stepCount = 5;
      m.steps[0] = { -50,  50, 130, FACE_POUT,  SND_ANGRY, LED_PAT_ALERT, "Nope!" };
      m.steps[1] = {  50, -50, 130, FACE_ANGRY, SND_NONE,  LED_PAT_ALERT, "" };
      m.steps[2] = { -50,  50, 130, FACE_POUT,  SND_NONE,  LED_PAT_ALERT, "" };
      m.steps[3] = {  50, -50, 130, FACE_ANGRY, SND_NONE,  LED_PAT_ALERT, "" };
      m.steps[4] = {   0,   0, 100, FACE_POUT,  SND_NONE,  LED_PAT_BREATH, "" };
      break;

    case SEQ_EXPLORE_ARC: {
      strlcpy(m.name, "explore_arc", sizeof(m.name));
      int turnBias = random(2) ? 1 : -1;
      m.stepCount = 4;
      m.steps[0] = { (int8_t)(52 + turnBias * 14), (int8_t)(52 - turnBias * 14), (uint16_t)random(600, 1100), FACE_AWAKE, SND_CURIOUS, LED_PAT_CALM, "Exploring..." };
      m.steps[1] = {   0,   0, 260, FACE_SUSPICIOUS, SND_NONE, LED_PAT_CALM, "" };
      m.steps[2] = { (int8_t)(turnBias * 58), (int8_t)(-turnBias * 58), (uint16_t)random(260, 520), FACE_NEUTRAL, SND_CLICK, LED_PAT_CALM, "" };
      m.steps[3] = {   0,   0, 120, FACE_NEUTRAL, SND_NONE, LED_PAT_BREATH, "" };
      break;
    }

    default:
      return;
  }
  startMacro(m, false);
}

void MotionEngine::tick10ms(unsigned long now) {
  // Deadman safety for joystick driving
  if (_manualDriving && (now - _lastManualMs > JOYSTICK_DEADMAN_MS)) {
    _manualDriving = false;
    _chA.targetCmd = 0;
    _chB.targetCmd = 0;
  }

  // Timed tank drive completion
  if (_timedActive && now >= _timedUntil) {
    _timedActive   = false;
    _chA.targetCmd = 0;
    _chB.targetCmd = 0;
  }

  // Keyframe macro advancement
  if (_seqActive && now >= _seqStepUntil) {
    uint8_t next = _seqIdx + 1;
    if (next < _activeMacro.stepCount) {
      enterStep(next, now);
    } else if (_activeMacro.loop) {
      enterStep(0, now);
    } else {
      _seqActive     = false;
      _chA.targetCmd = 0;
      _chB.targetCmd = 0;
    }
  }

  uint8_t minA = _cfg ? _cfg->motorMinPwmA : 65;
  uint8_t minB = _cfg ? _cfg->motorMinPwmB : 65;
  int8_t  trA  = _cfg ? _cfg->motorTrimA   : 0;
  int8_t  trB  = _cfg ? _cfg->motorTrimB   : 0;

  updateChannel(_chA, minA, trA, now);
  updateChannel(_chB, minB, trB, now);
}
