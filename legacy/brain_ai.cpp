#include "brain_ai.h"
#include "touch_dsp.h"
#include "motion_engine.h"
#include "audio_led.h"
#include "oled_ui.h"
#include "groq_ai.h"
#include <Wire.h>
#include <math.h>
#include <string.h>

BrainAi brain;

static portMUX_TYPE gBrainMux = portMUX_INITIALIZER_UNLOCKED;

void BrainAi::begin(RobotConfig* cfg) {
  _cfg = cfg;
  memoryFs.loadBrain(_blob);

  // Restore gentle long-term baseline from lifetime averages
  _happiness = clampF(_blob.stats.avgHappiness, 0.35f, 0.78f);
  _affection = clampF(_blob.stats.avgAffection, 0.20f, 0.75f);

  unsigned long now = millis();
  _lastInteractMs = now;
  _lastTickMs     = now;
  _nextAutoMs     = now + 6000UL;
  _nextThoughtMs  = now + 7000UL;
  _nextChirpMs    = now + 10000UL;

  probeImu();
  for (int i = 0; i < ACT_COUNT; i++) _actionProbs[i] = 1.0f / (float)ACT_COUNT;
}

void BrainAi::probeImu() {
  Wire.beginTransmission(MPU6050_I2C_ADDR);
  if (Wire.endTransmission() != 0) {
    _imuPresent = false;
    return;
  }
  Wire.beginTransmission(MPU6050_I2C_ADDR);
  Wire.write(0x75); // WHO_AM_I
  if (Wire.endTransmission(false) == 0 && Wire.requestFrom((uint8_t)MPU6050_I2C_ADDR, (uint8_t)1) == 1) {
    uint8_t who = Wire.read();
    if (who == 0x68 || who == 0x98) {
      Wire.beginTransmission(MPU6050_I2C_ADDR);
      Wire.write(0x6B);
      Wire.write(0x00);
      Wire.endTransmission();
      _imuPresent = true;
      Serial.println("[IMU] Optional MPU6050 detected & enabled");
    }
  }
}

void BrainAi::pollImu(unsigned long now) {
  if (!_imuPresent || (now - _lastImuMs < 60)) return;
  _lastImuMs = now;

  Wire.beginTransmission(MPU6050_I2C_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)MPU6050_I2C_ADDR, (uint8_t)6) != 6) return;

  int16_t ax = (int16_t)((Wire.read() << 8) | Wire.read());
  int16_t ay = (int16_t)((Wire.read() << 8) | Wire.read());
  int16_t az = (int16_t)((Wire.read() << 8) | Wire.read());
  float fax = ax / 16384.0f;
  float fay = ay / 16384.0f;
  float faz = az / 16384.0f;
  float mag = sqrtf(fax * fax + fay * fay + faz * faz);

  if (fabsf(mag - _lastAccSum) > 1.15f) {
    wakeAll(now);
    _fear = clampF(_fear + 0.35f, 0, 1);
    _startleUntil = now + 1500UL;
    oledUi.say("Whoa! Shaken!", 1800, FACE_SURPRISED);
    audioLed.playSound(SND_SURPRISED);
  }
  _lastAccSum = mag;
}

void BrainAi::queueJournal(const char* kind, const char* detail) {
  portENTER_CRITICAL(&gBrainMux);
  strlcpy(_jKind, kind, sizeof(_jKind));
  strlcpy(_jDet,  detail, sizeof(_jDet));
  _hasJournalPending = true;
  portEXIT_CRITICAL(&gBrainMux);
}

void BrainAi::startMacroByName(const char* name, bool loop) {
  if (!name || !name[0]) return;
  portENTER_CRITICAL(&gBrainMux);
  strlcpy(_macroReqName, name, sizeof(_macroReqName));
  _macroReqLoop = loop;
  _hasMacroReq  = true;
  portEXIT_CRITICAL(&gBrainMux);
}

bool BrainAi::consumeBrainDirty() {
  bool d = _brainDirty;
  _brainDirty = false;
  return d;
}

bool BrainAi::consumeConfigDirty() {
  bool d = _configDirty;
  _configDirty = false;
  return d;
}

bool BrainAi::popPendingJournal(char* kindOut, size_t kLen, char* detOut, size_t dLen) {
  portENTER_CRITICAL(&gBrainMux);
  bool has = _hasJournalPending;
  if (has) {
    strlcpy(kindOut, _jKind, kLen);
    strlcpy(detOut,  _jDet,  dLen);
    _hasJournalPending = false;
  }
  portEXIT_CRITICAL(&gBrainMux);
  return has;
}

bool BrainAi::popPendingMacroLoad(char* nameOut, size_t nLen, bool& loopOut) {
  portENTER_CRITICAL(&gBrainMux);
  bool has = _hasMacroReq;
  if (has) {
    strlcpy(nameOut, _macroReqName, nLen);
    loopOut = _macroReqLoop;
    _hasMacroReq = false;
  }
  portEXIT_CRITICAL(&gBrainMux);
  return has;
}

void BrainAi::wakeAll(unsigned long now) {
  _lastInteractMs = now;
  if (_screensaver) {
    _screensaver = false;
    oledUi.wake();
  } else {
    oledUi.setDimmed(false);
  }
  if (_sleeping) {
    _sleeping = false;
    _dreaming = false;
    oledUi.say("Good morning!", 2000, FACE_AWAKE);
    audioLed.playSound(SND_WAKE);
    audioLed.setPattern(LED_PAT_BREATH);
  }
}

void BrainAi::setMode(RobotMode m, unsigned long now) {
  if (m >= MODE_COUNT) return;
  motion.stopAll();
  _mode = m;
  _lastInteractMs = now;
  wakeAll(now);

  switch (_mode) {
    case MODE_COMPANION:
      audioLed.setPattern(LED_PAT_BREATH);
      oledUi.say("Mode: Companion", 2000, FACE_HAPPY);
      audioLed.playSound(SND_CONFIRM);
      break;
    case MODE_EXPLORER:
      audioLed.setPattern(LED_PAT_CALM);
      oledUi.say("Mode: Explorer", 2000, FACE_AWAKE);
      audioLed.playSound(SND_CURIOUS);
      _nextAutoMs = now + 900UL;
      break;
    case MODE_SENTRY:
      audioLed.setPattern(LED_PAT_CALM);
      oledUi.say("Sentry Armed!", 2200, FACE_SUSPICIOUS);
      audioLed.playSound(SND_CONFIRM);
      break;
    case MODE_GAME:
      audioLed.setPattern(LED_PAT_GAME);
      _gameScore = 0;
      _gameLen   = 2;
      _gameState = GS_INTRO;
      _gameTimer = now + 900UL;
      oledUi.say("Touch Game Ready!", 1800, FACE_EXCITED);
      audioLed.playSound(SND_PLAYFUL);
      break;
    case MODE_MACRO:
      audioLed.setPattern(LED_PAT_SPARKLE);
      oledUi.say("Mode: Macro Show", 2000, FACE_COOL);
      audioLed.playSound(SND_CONFIRM);
      break;
    default:
      break;
  }
  queueJournal("mode", modeToName(_mode));
}

void BrainAi::buildContext(unsigned long now) {
  float recency = 1.0f - min(1.0f, (float)(now - _lastInteractMs) / 90000.0f);
  _ctx[0] = 1.0f;
  _ctx[1] = clampF(_happiness - _anger * 0.9f - _fear * 0.7f, -1.0f, 1.0f);
  _ctx[2] = clampF((_curiosity + _anger + _fear) * 0.8f - 0.5f, -1.0f, 1.0f);
  _ctx[3] = _energy * 2.0f - 1.0f;
  _ctx[4] = _boredom * 2.0f - 1.0f;
  _ctx[5] = _touchWarmth * 2.0f - 1.0f;
  _ctx[6] = _touchStress * 2.0f - 1.0f;
  _ctx[7] = recency * 2.0f - 1.0f;
}

void BrainAi::applyReward(float reward, const char* source, bool explicitUi) {
  reward = clampF(reward, -1.0f, 1.0f);
  int8_t act = _lastAction;
  if (act < 0 || act >= ACT_COUNT) {
    act = ACT_NUDGE;
  }

  unsigned long age = millis() - _lastActionMs;
  if (explicitUi || age <= 18000UL) {
    float pred = 0.0f;
    for (int i = 0; i < BRAIN_CTX_DIM; i++) {
      pred += _blob.weights[act][i] * _lastCtx[i];
    }
    float err = clampF(reward - pred * 0.45f, -1.2f, 1.2f);
    for (int i = 0; i < BRAIN_CTX_DIM; i++) {
      float w = _blob.weights[act][i] * 0.992f + 0.13f * err * _lastCtx[i];
      _blob.weights[act][i] = clampF(w, -2.2f, 2.2f);
    }
    _blob.actionCounts[act]++;
    _blob.actionAvgReward[act] = _blob.actionAvgReward[act] * 0.85f + reward * 0.15f;
    _blob.stats.totalTrainSteps++;
    _brainDirty = true;

    snprintf(_lastActionWhy, sizeof(_lastActionWhy), "%s %+.2f (%s)",
             actionToName((AutoActionId)act), reward, source);
  }

  if (explicitUi) {
    if (reward > 0) {
      _happiness = clampF(_happiness + 0.12f, 0, 1);
      _affection = clampF(_affection + 0.08f, 0, 1);
      oledUi.say("Yay! Learned +", 1800, FACE_LOVE);
      audioLed.playSound(SND_REWARD_UP);
    } else {
      _happiness = clampF(_happiness - 0.08f, 0, 1);
      oledUi.say("Okay, won't do", 1800, FACE_POUT);
      audioLed.playSound(SND_REWARD_DN);
    }
    queueJournal("reward", _lastActionWhy);
  }
}

void BrainAi::runCompanionAction(unsigned long now) {
  if (_sleeping || _screensaver || motion.isManualDriving() || motion.isSequenceActive()) return;
  if (oledUi.isMenuActive() || now < _nextAutoMs) return;

  buildContext(now);

  // Compute contextual UCB score per action + Softmax exploration
  float scores[ACT_COUNT];
  float maxS = -1e6f;
  float tau  = 0.25f + _curiosity * 0.55f; // higher curiosity -> richer exploration

  for (int a = 0; a < ACT_COUNT; a++) {
    float dot = 0.0f;
    for (int i = 0; i < BRAIN_CTX_DIM; i++) dot += _blob.weights[a][i] * _ctx[i];
    float ucb = 0.28f / sqrtf(1.0f + (float)_blob.actionCounts[a]);
    scores[a] = dot + ucb;
    if (scores[a] > maxS) maxS = scores[a];
  }

  float sumExp = 0.0f;
  for (int a = 0; a < ACT_COUNT; a++) {
    _actionProbs[a] = expf((scores[a] - maxS) / tau);
    sumExp += _actionProbs[a];
  }
  for (int a = 0; a < ACT_COUNT; a++) _actionProbs[a] /= sumExp;

  // Stochastic sample from Softmax distribution
  float r = (float)random(1000) / 1000.0f;
  float cum = 0.0f;
  int chosen = 0;
  for (int a = 0; a < ACT_COUNT; a++) {
    cum += _actionProbs[a];
    if (r <= cum) { chosen = a; break; }
  }

  _lastAction = (int8_t)chosen;
  _lastActionScore = scores[chosen];
  _lastActionMs = now;
  memcpy(_lastCtx, _ctx, sizeof(_ctx));
  _blob.actionCounts[chosen]++;
  _brainDirty = true;

  snprintf(_lastActionWhy, sizeof(_lastActionWhy), "%s (p=%d%%)",
           actionToName((AutoActionId)chosen), (int)(_actionProbs[chosen] * 100.0f));

  switch ((AutoActionId)chosen) {
    case ACT_EXPLORE: motion.startBuiltin(SEQ_EXPLORE_ARC); break;
    case ACT_NUDGE:   motion.startBuiltin(SEQ_NUDGE);       break;
    case ACT_SPIN:    motion.startBuiltin(SEQ_SPIN);        break;
    case ACT_DANCE:   motion.startBuiltin(SEQ_DANCE);       break;
    case ACT_PEEK:    motion.startBuiltin(SEQ_CURIOUS_SCAN);break;
    case ACT_PURR:    motion.startBuiltin(SEQ_PURR);        break;
    case ACT_CHIRP:
      oledUi.setFace(FACE_CUTE, 1300);
      audioLed.playSound(SND_CURIOUS);
      break;
    case ACT_RETREAT: motion.startBuiltin(SEQ_RETREAT);     break;
    default: break;
  }

  float activity = _boredom * 0.35f + _curiosity * 0.35f + _energy * 0.30f;
  unsigned long gap = (unsigned long)clampI((int)(9500.0f - activity * 5200.0f), 3200, 11000);
  _nextAutoMs = now + gap + random(0, 3500);
}

void BrainAi::runExplorerTick(unsigned long now) {
  if (_sleeping || _screensaver || motion.isManualDriving() || motion.isSequenceActive()) return;
  if (oledUi.isMenuActive() || now < _nextAutoMs) return;

  if (_energy < 0.22f) {
    oledUi.say("Resting a bit...", 2200, FACE_SLEEPY);
    _nextAutoMs = now + 8000UL;
    return;
  }

  int roll = random(100);
  if (roll < 55)      motion.startBuiltin(SEQ_EXPLORE_ARC);
  else if (roll < 85) motion.startBuiltin(SEQ_CURIOUS_SCAN);
  else                motion.startBuiltin(SEQ_SPIN);

  _nextAutoMs = now + 2200UL + random(0, 2200);
}

void BrainAi::showGamePromptStep(uint8_t plate) {
  static const float gx[4] = {  0.0f, -1.0f, 1.0f,  0.0f };
  static const float gy[4] = { -0.9f,  0.0f, 0.0f,  0.9f };
  static const char* lbl[4] = { "Tap TOP (D15)", "Tap LEFT (D33)", "Tap RIGHT (D32)", "Tap BACK (D4)" };
  static const SoundId snd[4] = { SND_GAME_STEP0, SND_GAME_STEP1, SND_GAME_STEP2, SND_GAME_STEP3 };

  oledUi.setGazeTarget(gx[plate], gy[plate], 600);
  oledUi.say(lbl[plate], 560, FACE_AWAKE);
  audioLed.playSound(snd[plate]);
  audioLed.pulsePink(300);
}

void BrainAi::runGameTick(unsigned long now) {
  if (now < _gameTimer) return;

  switch (_gameState) {
    case GS_INTRO:
      for (uint8_t i = 0; i < _gameLen && i < 16; i++) {
        _gameSeq[i] = (uint8_t)random(TOUCH_COUNT);
      }
      _gamePos = 0;
      _gameState = GS_SHOW_STEP;
      _gameTimer = now + 300UL;
      break;

    case GS_SHOW_STEP:
      if (_gamePos < _gameLen) {
        showGamePromptStep(_gameSeq[_gamePos]);
        _gamePos++;
        _gameState = GS_SHOW_GAP;
        _gameTimer = now + 560UL;
      } else {
        _gamePos = 0;
        _gameState = GS_WAIT_INPUT;
        _gameTimer = now + 12000UL; // 12s timeout per turn
        char msg[24];
        snprintf(msg, sizeof(msg), "Your turn! Sc:%u", _gameScore);
        oledUi.say(msg, 3500, FACE_AWAKE);
      }
      break;

    case GS_SHOW_GAP:
      _gameState = GS_SHOW_STEP;
      _gameTimer = now + 220UL;
      break;

    case GS_WAIT_INPUT:
      // Timed out waiting for player
      audioLed.playSound(SND_GAME_FAIL);
      oledUi.say("Time up!", 2000, FACE_SAD);
      _gameScore = 0;
      _gameLen = 2;
      _gameState = GS_GAME_OVER;
      _gameTimer = now + 2400UL;
      break;

    case GS_LEVEL_UP:
      if (_gameLen < 12) _gameLen++;
      _gameState = GS_INTRO;
      _gameTimer = now + 700UL;
      break;

    case GS_GAME_OVER:
      _gameState = GS_INTRO;
      _gameTimer = now + 900UL;
      break;
  }
}

void BrainAi::handleGamePlatePress(uint8_t plate, unsigned long now) {
  if (_gameState != GS_WAIT_INPUT || plate >= TOUCH_COUNT) return;

  static const SoundId snd[4] = { SND_GAME_STEP0, SND_GAME_STEP1, SND_GAME_STEP2, SND_GAME_STEP3 };
  audioLed.playSound(snd[plate]);
  audioLed.pulsePink(220);

  if (plate == _gameSeq[_gamePos]) {
    _gamePos++;
    _gameTimer = now + 12000UL;
    if (_gamePos >= _gameLen) {
      _gameScore += _gameLen * 10;
      if (_gameScore > _blob.stats.gameHighScore) {
        _blob.stats.gameHighScore = _gameScore;
        _brainDirty = true;
      }
      _happiness = clampF(_happiness + 0.15f, 0, 1);
      motion.startBuiltin(SEQ_WIGGLE);
      audioLed.playSound(SND_GAME_WIN);
      char msg[24];
      snprintf(msg, sizeof(msg), "Nice! Score: %u", _gameScore);
      oledUi.say(msg, 1800, FACE_EXCITED);
      _gameState = GS_LEVEL_UP;
      _gameTimer = now + 1900UL;
    }
  } else {
    audioLed.playSound(SND_GAME_FAIL);
    motion.startBuiltin(SEQ_SHAKE_NO);
    char msg[24];
    snprintf(msg, sizeof(msg), "Oops! Final: %u", _gameScore);
    oledUi.say(msg, 2200, FACE_SAD);
    _gameScore = 0;
    _gameLen   = 2;
    _gameState = GS_GAME_OVER;
    _gameTimer = now + 2400UL;
  }
}

void BrainAi::handleCompanionGesture(const TouchGesture& g, unsigned long now) {
  switch (g.type) {
    case TG_PRESS:
      if (g.plate == 1)      oledUi.setGazeTarget(-1.0f, -0.2f, 1100);
      else if (g.plate == 2) oledUi.setGazeTarget( 1.0f, -0.2f, 1100);
      else if (g.plate == 0) oledUi.setGazeTarget( 0.0f, -0.8f, 900);
      else if (g.plate == 3) oledUi.setGazeTarget( 0.0f,  0.8f, 900);
      audioLed.pulsePink(250);
      break;

    case TG_TAP:
      _blob.stats.lifetimeInteractions++;
      _brainDirty = true;
      if (g.plate == 0) {
        _happiness  = clampF(_happiness + 0.12f, 0, 1);
        _loneliness = clampF(_loneliness - 0.14f, 0, 1);
        _anger      = clampF(_anger - 0.10f, 0, 1);
        _touchWarmth = clampF(_touchWarmth + 0.25f, 0, 1);
        oledUi.setFace(_happiness > 0.78f ? FACE_EXCITED : FACE_HAPPY, 1800);
        audioLed.playSound(SND_HAPPY);
        applyReward(0.65f, "tap0", false);
      } else if (g.plate == 3) {
        _curiosity = clampF(_curiosity + 0.10f, 0, 1);
        _boredom   = clampF(_boredom - 0.12f, 0, 1);
        motion.startBuiltin(SEQ_WIGGLE);
        applyReward(0.45f, "wiggle", false);
      } else {
        _curiosity = clampF(_curiosity + 0.06f, 0, 1);
        audioLed.playSound(SND_CLICK);
      }
      break;

    case TG_DOUBLE_TAP:
      _blob.stats.lifetimeInteractions++;
      _happiness = clampF(_happiness + 0.14f, 0, 1);
      _curiosity = clampF(_curiosity + 0.12f, 0, 1);
      if (g.plate == 0) {
        motion.startBuiltin(SEQ_DANCE);
        oledUi.say("Dance time!", 1800, FACE_EXCITED);
        applyReward(0.8f, "dbl0", false);
      } else if (g.plate == 1 || g.plate == 2) {
        oledUi.setFace(FACE_WINK, 1400);
        audioLed.playSound(SND_PLAYFUL);
      }
      break;

    case TG_LONG_HOLD:
      _affection   = clampF(_affection + 0.18f, 0, 1);
      _happiness   = clampF(_happiness + 0.14f, 0, 1);
      _anger       = clampF(_anger - 0.22f, 0, 1);
      _fear        = clampF(_fear - 0.20f, 0, 1);
      _touchWarmth = clampF(_touchWarmth + 0.45f, 0, 1);
      if (g.plate == 3) {
        motion.stopAll();
        oledUi.say("Calm & safe...", 2200, FACE_CUTE);
        audioLed.playSound(SND_LOVE);
      } else {
        motion.startBuiltin(SEQ_PURR);
        oledUi.say("So nice!", 2000, FACE_LOVE);
      }
      applyReward(0.85f, "hold", false);
      break;

    case TG_DEEP_HOLD:
      _affection = clampF(_affection + 0.25f, 0, 1);
      _happiness = clampF(_happiness + 0.20f, 0, 1);
      oledUi.say("I love this <3", 2500, FACE_LOVE);
      audioLed.playSound(SND_LOVE);
      audioLed.setPattern(LED_PAT_HEARTBEAT, 3000);
      applyReward(1.0f, "deep", false);
      break;

    case TG_SWIPE_FWD:
      _affection   = clampF(_affection + 0.20f, 0, 1);
      _happiness   = clampF(_happiness + 0.16f, 0, 1);
      _touchWarmth = clampF(_touchWarmth + 0.50f, 0, 1);
      motion.startBuiltin(SEQ_PURR);
      oledUi.say("Smooth stroke~", 2000, FACE_LOVE);
      applyReward(0.90f, "swipe+", false);
      break;

    case TG_SWIPE_REV:
      _curiosity = clampF(_curiosity + 0.20f, 0, 1);
      motion.startBuiltin(SEQ_SPIN);
      oledUi.say("Tickle spin!", 1800, FACE_EXCITED);
      applyReward(0.60f, "swipe-", false);
      break;

    case TG_RAPID_POKE:
      _anger       = clampF(_anger + 0.22f, 0, 1);
      _touchStress = clampF(_touchStress + 0.35f, 0, 1);
      motion.startBuiltin(SEQ_SHAKE_NO);
      oledUi.say("Hey, gentle pls!", 2000, FACE_POUT);
      applyReward(-0.55f, "poke", false);
      break;

    case TG_CHORD_PINCH:
      _anger       = clampF(_anger + 0.45f, 0, 1);
      _fear        = clampF(_fear + 0.30f, 0, 1);
      _happiness   = clampF(_happiness - 0.25f, 0, 1);
      _touchStress = clampF(_touchStress + 0.65f, 0, 1);
      motion.startBuiltin(SEQ_RETREAT);
      oledUi.say("Hey! Don't pinch!", 2200, FACE_ANGRY);
      applyReward(-0.90f, "pinch", false);
      queueJournal("pinch", "Dual side pinch retreat");
      if (_cfg && _cfg->groqAutoThought && groqAi.isReady()) {
        RobotSnapshot snap; copySnapshot(snap, 100, 29);
        groqAi.enqueueThought("User pinched both my sides! React indignantly.", snap);
      }
      break;

    case TG_CHORD_HUG:
      _happiness   = clampF(_happiness + 0.30f, 0, 1);
      _affection   = clampF(_affection + 0.30f, 0, 1);
      _loneliness  = 0.0f;
      _anger       = 0.0f;
      _touchWarmth = 1.0f;
      oledUi.say("Warm hug!! <3", 2400, FACE_LOVE);
      audioLed.playSound(SND_LOVE);
      audioLed.setPattern(LED_PAT_HEARTBEAT, 3500);
      applyReward(1.0f, "hug", false);
      if (_cfg && _cfg->groqAutoThought && groqAi.isReady()) {
        RobotSnapshot snap; copySnapshot(snap, 100, 29);
        groqAi.enqueueThought("User just gave me a warm hug on both pads!", snap);
      }
      break;

    default:
      break;
  }
}

void BrainAi::handleGesture(const TouchGesture& g, unsigned long now) {
  // Any physical touch wakes screensaver & refreshes interaction time
  _lastInteractMs = now;
  wakeAll(now);

  // Let OLED Menu / Info Pages handle gestures first when open
  MenuActionId act = MA_NONE;
  char arg[24] = {0};
  if (oledUi.handleTouchForUi(g, act, arg, sizeof(arg))) {
    if (g.type == TG_TAP || g.type == TG_TRIPLE_TAP) {
      audioLed.playSound(SND_CLICK);
    }
    switch (act) {
      case MA_NEXT_MODE:
        setMode((RobotMode)((_mode + 1) % MODE_COUNT), now);
        break;
      case MA_RUN_MACRO:
        startMacroByName(arg, false);
        break;
      case MA_TOGGLE_HUD:
        if (_cfg) { _cfg->hudEnabled = !_cfg->hudEnabled; _configDirty = true; }
        break;
      case MA_TOGGLE_SOUND:
        if (_cfg) { _cfg->buzzerEnabled = !_cfg->buzzerEnabled; _configDirty = true; }
        break;
      case MA_TOGGLE_INVERT:
        if (_cfg) { _cfg->invertMotors = !_cfg->invertMotors; _configDirty = true; }
        break;
      case MA_CALIBRATE_TOUCH:
        touchDsp.startCalibration();
        oledUi.say("Calibrating...", 1000, FACE_NEUTRAL);
        break;
      case MA_SLEEP_NOW:
        _sleeping = true;
        break;
      default:
        break;
    }
    return;
  }

  // Sentry mode alarm trigger on any touch press
  if (_mode == MODE_SENTRY) {
    if (g.type == TG_PRESS) {
      _blob.stats.sentryTriggers++;
      _brainDirty = true;
      audioLed.playSound(SND_ALARM);
      audioLed.setPattern(LED_PAT_ALERT, 3000);
      char msg[24];
      snprintf(msg, sizeof(msg), "INTRUDER! Plate %u", g.plate);
      oledUi.say(msg, 2800, FACE_ALERT);
      queueJournal("sentry", msg);
    }
    return;
  }

  // Rhythm Game input
  if (_mode == MODE_GAME) {
    if (g.type == TG_PRESS) handleGamePlatePress(g.plate, now);
    return;
  }

  // Default Companion / Explorer / Macro reaction
  handleCompanionGesture(g, now);
}

void BrainAi::updateHomeostasis(unsigned long now) {
  float dt = clampF((float)(now - _lastTickMs) / 1000.0f, 0.01f, 0.25f);
  _lastTickMs = now;

  unsigned long since = now - _lastInteractMs;

  // Gentle emotional decay toward neutral baselines
  _happiness  += (0.45f - _happiness) * 0.015f * dt;
  _anger       = max(0.0f, _anger - 0.05f * dt);
  _fear        = max(0.0f, _fear  - 0.04f * dt);
  _curiosity  += (0.55f - _curiosity) * 0.01f * dt;
  _touchWarmth = max(0.0f, _touchWarmth - 0.025f * dt);
  _touchStress = max(0.0f, _touchStress - 0.035f * dt);

  if (_sleeping) {
    _energy = clampF(_energy + 0.035f * dt, 0, 1);
    if (!_dreaming && _energy > 0.35f && random(1000) < 6) {
      _dreaming = true;
      _dreamUntil = now + 4000UL + random(0, 4000);
    }
    if (_dreaming && now >= _dreamUntil) _dreaming = false;
    if (_energy > 0.85f) {
      _sleeping = false;
      _dreaming = false;
      _happiness = clampF(_happiness + 0.15f, 0, 1);
      oledUi.say("Rested & ready!", 2000, FACE_AWAKE);
      audioLed.playSound(SND_WAKE);
    }
  } else {
    float drain = motion.isMoving() ? 0.008f : 0.0012f;
    _energy = clampF(_energy - drain * dt, 0, 1);
    if (_energy < 0.12f) {
      _sleeping = true;
      motion.stopAll();
      oledUi.say("So sleepy... zzz", 2200, FACE_SLEEPY);
      audioLed.playSound(SND_SLEEPY);
    }
  }

  if (since > 15000UL) _boredom    = clampF(_boredom    + 0.012f * dt, 0, 1);
  else                 _boredom    = clampF(_boredom    - 0.080f * dt, 0, 1);

  if (since > 35000UL) _loneliness = clampF(_loneliness + 0.008f * dt, 0, 1);
  else                 _loneliness = clampF(_loneliness - 0.090f * dt, 0, 1);

  _affection += (0.28f - _affection) * 0.004f * dt;

  // Lifetime trait EMA
  _blob.stats.avgHappiness = _blob.stats.avgHappiness * 0.999f + _happiness * 0.001f;
  _blob.stats.avgAffection = _blob.stats.avgAffection * 0.999f + _affection * 0.001f;
}

void BrainAi::updateMood(unsigned long now) {
  MoodId m = MOOD_CALM;
  if (_sleeping)                          m = _dreaming ? MOOD_DREAMING : MOOD_SLEEPY;
  else if (now < _startleUntil)           m = MOOD_SURPRISED;
  else if (_happiness > 0.85f)            m = MOOD_EUPHORIC;
  else if (_anger > 0.55f)                m = MOOD_ANGRY;
  else if (_fear > 0.45f)                 m = MOOD_SCARED;
  else if (_fear > 0.25f && _anger > 0.2f)m = MOOD_ANXIOUS;
  else if (_affection > 0.55f && _loneliness > 0.38f) m = MOOD_JEALOUS;
  else if (_happiness > 0.66f)            m = MOOD_HAPPY;
  else if (_curiosity > 0.68f && _energy > 0.4f) m = MOOD_PLAYFUL;
  else if (_curiosity > 0.52f)            m = MOOD_CURIOUS;
  else if (_loneliness > 0.58f)           m = MOOD_LONELY;
  else if (_boredom > 0.58f)              m = MOOD_BORED;
  else if (_energy < 0.26f)               m = MOOD_SLEEPY;
  else if (_happiness < 0.28f)            m = MOOD_SAD;
  else if (_affection > 0.58f && _happiness > 0.50f) m = MOOD_CONTENT;
  _mood = m;
}

void BrainAi::showMoodThought(unsigned long now) {
  if (_screensaver || _sleeping || _mode != MODE_COMPANION || oledUi.isMenuActive()) return;
  if (now < _nextThoughtMs || oledUi.activeText()[0] != '\0') return;

  if (_cfg && _cfg->groqAutoThought && groqAi.isReady()) {
    _nextThoughtMs = now + GROQ_THOUGHT_MS;
    RobotSnapshot snap;
    copySnapshot(snap, 100, 29);
    groqAi.enqueueThought("Spontaneous inner thought while idle", snap);
    return;
  }

  _nextThoughtMs = now + 15000UL + random(0, 10000);

  const char* msg = nullptr;
  switch (_mood) {
    case MOOD_EUPHORIC:  msg = "Best day ever!!";  break;
    case MOOD_HAPPY:     msg = "Feeling great :)"; break;
    case MOOD_PLAYFUL:   msg = "Wanna play?";      break;
    case MOOD_CURIOUS:   msg = "What's around?";   break;
    case MOOD_CONTENT:   msg = "Cozy & happy";     break;
    case MOOD_BORED:     msg = "Tap me to play!";  break;
    case MOOD_LONELY:    msg = "Miss you...";      break;
    case MOOD_ANXIOUS:   msg = "Feeling jittery";  break;
    case MOOD_JEALOUS:   msg = "Pay attention!";   break;
    case MOOD_ANGRY:     msg = "Need space!";      break;
    case MOOD_SAD:       msg = "Need a hug...";    break;
    default:             msg = nullptr;            break;
  }
  if (msg) oledUi.say(msg, 2400);
}

void BrainAi::emitIdleVocal(unsigned long now) {
  if (_screensaver || _sleeping || _mode != MODE_COMPANION || audioLed.isAudioActive()) return;
  if (now < _nextChirpMs) return;
  _nextChirpMs = now + 13000UL + random(0, 12000);

  switch (_mood) {
    case MOOD_EUPHORIC:
    case MOOD_HAPPY:     audioLed.playSound(SND_HAPPY);   break;
    case MOOD_PLAYFUL:
    case MOOD_CURIOUS:   audioLed.playSound(SND_CURIOUS); break;
    case MOOD_LONELY:
    case MOOD_SAD:       audioLed.playSound(SND_SAD);     break;
    case MOOD_ANGRY:
    case MOOD_JEALOUS:   audioLed.playSound(SND_ANGRY);   break;
    default: break;
  }
}

void BrainAi::dispatchCommand(const CommandMsg& cmd, unsigned long now) {
  if (cmd.type != CMD_NONE) _lastInteractMs = now;
  if (cmd.type != CMD_SLEEP_NOW && cmd.type != CMD_NONE) wakeAll(now);

  switch (cmd.type) {
    case CMD_DRIVE:
      motion.setManualDrive(cmd.i1, cmd.i2);
      if (abs(cmd.i1) > 10) oledUi.setGazeTarget(cmd.i1 > 0 ? 0.9f : -0.9f, -0.1f, 350);
      _boredom = clampF(_boredom - 0.04f, 0, 1);
      break;

    case CMD_RAW_TANK:
      motion.setTimedTank((int8_t)cmd.i1, (int8_t)cmd.i2, (uint16_t)clampI((int)cmd.f1, 50, 10000));
      break;

    case CMD_STOP:
      motion.stopAll();
      if (_lastAction >= 0 && (now - _lastActionMs < 4000UL)) {
        applyReward(-0.50f, "stop", false);
      }
      break;

    case CMD_SET_MODE:
      setMode((RobotMode)clampI(cmd.i1, 0, MODE_COUNT - 1), now);
      break;

    case CMD_SET_FACE: {
      FaceExpr fe = (FaceExpr)clampI(cmd.i1, 0, FACE_COUNT - 1);
      oledUi.setFace(fe, (uint16_t)clampI(cmd.i2 > 0 ? cmd.i2 : 1800, 300, 15000));
      if (fe == FACE_HAPPY)          { _happiness = clampF(_happiness + 0.1f, 0, 1); audioLed.playSound(SND_HAPPY); }
      else if (fe == FACE_LOVE)      { _affection = clampF(_affection + 0.15f, 0, 1); audioLed.playSound(SND_LOVE); }
      else if (fe == FACE_ANGRY)     { _anger     = clampF(_anger + 0.12f, 0, 1); audioLed.playSound(SND_ANGRY); }
      else if (fe == FACE_SCARED)    { _fear      = clampF(_fear + 0.12f, 0, 1); audioLed.playSound(SND_SCARED); }
      else if (fe == FACE_SURPRISED) { _startleUntil = now + 1200UL; audioLed.playSound(SND_SURPRISED); }
      else if (fe == FACE_SAD)       { _happiness = clampF(_happiness - 0.1f, 0, 1); audioLed.playSound(SND_SAD); }
      else if (fe == FACE_SLEEPY)    { audioLed.playSound(SND_SLEEPY); }
      break;
    }

    case CMD_SAY: {
      FaceExpr fe = (cmd.i2 >= 0 && cmd.i2 < FACE_COUNT) ? (FaceExpr)cmd.i2 : FACE_COUNT;
      uint16_t dur = (uint16_t)clampI(cmd.i1 > 0 ? cmd.i1 : 3200, 800, 15000);
      oledUi.say(cmd.text, dur, fe);
      audioLed.playSound(SND_CURIOUS);
      break;
    }

    case CMD_PLAY_SOUND:
      audioLed.playSound((SoundId)clampI(cmd.i1, 0, SND_COUNT - 1));
      break;

    case CMD_PLAY_TONE:
      audioLed.playTone((uint16_t)clampI(cmd.i1, 60, 7500), (uint16_t)clampI(cmd.i2, 20, 4000));
      break;

    case CMD_PLAY_RTTTL:
      audioLed.playRtttl(cmd.text);
      break;

    case CMD_REWARD:
      applyReward(cmd.f1, "ui", true);
      break;

    case CMD_PET:
      _blob.stats.lifetimeInteractions++;
      _happiness   = clampF(_happiness + 0.18f, 0, 1);
      _affection   = clampF(_affection + 0.15f, 0, 1);
      _loneliness  = clampF(_loneliness - 0.20f, 0, 1);
      _touchWarmth = clampF(_touchWarmth + 0.40f, 0, 1);
      motion.startBuiltin(SEQ_PURR);
      oledUi.say("Aww, thanks!", 2000, FACE_LOVE);
      audioLed.setPattern(LED_PAT_HEARTBEAT, 2000);
      applyReward(0.75f, "web_pet", false);
      break;

    case CMD_TICKLE:
      _blob.stats.lifetimeInteractions++;
      _happiness = clampF(_happiness + 0.15f, 0, 1);
      _curiosity = clampF(_curiosity + 0.12f, 0, 1);
      motion.startBuiltin(SEQ_WIGGLE);
      oledUi.say("Hehe! Tickles!", 1800, FACE_EXCITED);
      applyReward(0.60f, "tickle", false);
      break;

    case CMD_BLINK:
      oledUi.triggerBlink(160);
      break;

    case CMD_CALIBRATE_TOUCH:
      touchDsp.startCalibration();
      oledUi.say("Calibrating...", 1000, FACE_NEUTRAL);
      break;

    case CMD_SET_PAGE:
      oledUi.setPage((OledPage)clampI(cmd.i1, 0, PAGE_COUNT - 1));
      break;

    case CMD_LED_TOGGLE:
      if (cmd.i1 == 0) audioLed.toggleManualD2();
      else             audioLed.toggleManualD12();
      break;

    case CMD_BUZZER_TOGGLE:
      if (_cfg) {
        _cfg->buzzerEnabled = !_cfg->buzzerEnabled;
        if (!_cfg->buzzerEnabled) audioLed.clearAudio();
        _configDirty = true;
      }
      break;

    case CMD_RUN_MACRO:
      startMacroByName(cmd.text, cmd.i1 != 0);
      break;

    case CMD_BUILTIN_SEQ:
      motion.startBuiltin((BuiltinSeq)clampI(cmd.i1, 0, SEQ_EXPLORE_ARC));
      break;

    case CMD_SLEEP_NOW:
      motion.stopAll();
      _sleeping = true;
      oledUi.say("Nighty night...", 1800, FACE_SLEEPY);
      audioLed.playSound(SND_SLEEPY);
      break;

    case CMD_RESET_BRAIN:
      memoryFs.initDefaultBrain(_blob);
      _brainDirty = true;
      oledUi.say("Memory wiped!", 2000, FACE_SURPRISED);
      queueJournal("reset", "Brain weights & stats cleared");
      break;

    default:
      break;
  }
}

void BrainAi::tick50ms(unsigned long now) {
  // Check newly entered macro keyframes emitted by MotionEngine
  MacroStep st;
  if (motion.popStartedStep(st)) {
    if (st.face < FACE_COUNT)  oledUi.setFace((FaceExpr)st.face, st.durMs + 120);
    if (st.sound > SND_NONE)   audioLed.playSound((SoundId)st.sound);
    if (st.led > LED_PAT_OFF)  audioLed.setPattern((LedPattern)st.led, st.durMs + 100);
    if (st.text[0])            oledUi.say(st.text, st.durMs + 250);
  }

  pollImu(now);
  updateHomeostasis(now);
  updateMood(now);

  // Screensaver / OLED burn-in dimmer
  unsigned long ssMs = (unsigned long)(_cfg ? clampI(_cfg->screensaverMin, 1, 30) : 6) * 60000UL;
  unsigned long idleMs = now - _lastInteractMs;
  if (!_screensaver && idleMs > ssMs) {
    _screensaver = true;
    oledUi.setDisplayOff(true);
    motion.stopAll();
  } else if (!_screensaver && ssMs > 45000UL && idleMs > ssMs - 45000UL) {
    oledUi.setDimmed(true);
  }

  switch (_mode) {
    case MODE_COMPANION:
      if (_cfg && _cfg->autoExplore) runCompanionAction(now);
      showMoodThought(now);
      emitIdleVocal(now);
      break;
    case MODE_EXPLORER:
      runExplorerTick(now);
      break;
    case MODE_GAME:
      runGameTick(now);
      break;
    default:
      break;
  }
}

void BrainAi::copySnapshot(RobotSnapshot& out, uint16_t ctrlHz, uint16_t oledFps) const {
  out.uptimeMs         = millis();
  out.freeHeap         = ESP.getFreeHeap();
  out.ctrlHz           = ctrlHz;
  out.oledFps          = oledFps;

  out.mode             = _mode;
  out.mood             = _mood;
  out.face             = oledUi.getCurrentFace();
  out.oledPage         = oledUi.getPage();
  out.menuActive       = oledUi.isMenuActive();
  out.sleeping         = _sleeping;
  out.dreaming         = _dreaming;
  out.screensaver      = _screensaver;
  out.imuPresent       = _imuPresent;
  out.calibratingTouch = touchDsp.isCalibrating();

  out.happiness  = _happiness;
  out.anger      = _anger;
  out.fear       = _fear;
  out.curiosity  = _curiosity;
  out.energy     = _energy;
  out.loneliness = _loneliness;
  out.boredom    = _boredom;
  out.affection  = _affection;

  out.leftCmd       = motion.getLeftCmd();
  out.rightCmd      = motion.getRightCmd();
  out.leftPwm       = motion.getLeftPwm();
  out.rightPwm      = motion.getRightPwm();
  out.manualDriving = motion.isManualDriving();

  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    out.touchActive[i]    = touchDsp.isActive(i);
    out.touchRaw[i]       = touchDsp.getRaw(i);
    out.touchBase[i]      = touchDsp.getBase(i);
    out.touchIntensity[i] = touchDsp.getIntensity(i);
  }

  out.buzzerOn   = audioLed.isAudioActive();
  out.ledD2Duty  = audioLed.getD2Duty();
  out.ledD12Duty = audioLed.getD12Duty();

  out.lastAction      = _lastAction;
  out.lastActionScore = _lastActionScore;
  memcpy(out.actionProbs, _actionProbs, sizeof(out.actionProbs));
  strlcpy(out.lastActionWhy, _lastActionWhy, sizeof(out.lastActionWhy));
  strlcpy(out.activeText,    oledUi.activeText(), sizeof(out.activeText));
  strlcpy(out.activeMacro,   motion.activeMacroName(), sizeof(out.activeMacro));

  out.gameScore            = _gameScore;
  out.gameHighScore        = _blob.stats.gameHighScore;
  out.lifetimeInteractions = _blob.stats.lifetimeInteractions;
  out.trainSteps           = _blob.stats.totalTrainSteps;
  out.sentryTriggers       = _blob.stats.sentryTriggers;
}
