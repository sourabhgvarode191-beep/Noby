#pragma once

// ============================================================================
//  NobyOS 2.0 — Cognitive Engine, Contextual RL, Modes & Homeostasis
// ============================================================================

#include "robot_types.h"
#include "memory_fs.h"
#include <Arduino.h>

class BrainAi {
public:
  void begin(RobotConfig* cfg);
  void tick50ms(unsigned long now);
  void dispatchCommand(const CommandMsg& cmd, unsigned long now);
  void handleGesture(const TouchGesture& g, unsigned long now);

  void setMode(RobotMode m, unsigned long now);
  void applyReward(float reward, const char* source, bool explicitUi);
  void wakeAll(unsigned long now);

  void copySnapshot(RobotSnapshot& out, uint16_t ctrlHz, uint16_t oledFps) const;
  BrainBlob& getBlob() { return _blob; }

  // Safe Core-0 persistence hooks (never touch LittleFS from Core 1 directly)
  bool consumeBrainDirty();
  bool consumeConfigDirty();
  bool popPendingJournal(char* kindOut, size_t kLen, char* detOut, size_t dLen);
  bool popPendingMacroLoad(char* nameOut, size_t nLen, bool& loopOut);

private:
  enum GameState : uint8_t {
    GS_INTRO = 0,
    GS_SHOW_STEP,
    GS_SHOW_GAP,
    GS_WAIT_INPUT,
    GS_LEVEL_UP,
    GS_GAME_OVER
  };

  RobotConfig* _cfg = nullptr;
  BrainBlob    _blob;

  RobotMode _mode = MODE_COMPANION;
  MoodId    _mood = MOOD_CURIOUS;

  // 8 emotional dimensions (0..1)
  float _happiness  = 0.55f;
  float _anger      = 0.0f;
  float _fear       = 0.05f;
  float _curiosity  = 0.65f;
  float _energy     = 0.88f;
  float _loneliness = 0.0f;
  float _boredom    = 0.05f;
  float _affection  = 0.35f;

  // Short-term contextual traces
  float _touchWarmth = 0.0f;
  float _touchStress = 0.0f;
  bool  _sleeping    = false;
  bool  _dreaming    = false;
  bool  _screensaver = false;
  unsigned long _lastInteractMs = 0;
  unsigned long _dreamUntil     = 0;
  unsigned long _startleUntil   = 0;
  unsigned long _lastTickMs     = 0;
  unsigned long _nextAutoMs     = 0;
  unsigned long _nextThoughtMs  = 0;
  unsigned long _nextChirpMs    = 0;

  // Contextual RL state
  float         _ctx[BRAIN_CTX_DIM];
  float         _lastCtx[BRAIN_CTX_DIM];
  float         _actionProbs[ACT_COUNT];
  int8_t        _lastAction = -1;
  float         _lastActionScore = 0.0f;
  unsigned long _lastActionMs = 0;
  char          _lastActionWhy[36] = "idle";

  // Touch Rhythm Game state
  GameState     _gameState = GS_INTRO;
  uint8_t       _gameSeq[16];
  uint8_t       _gameLen   = 2;
  uint8_t       _gamePos   = 0;
  uint16_t      _gameScore = 0;
  unsigned long _gameTimer = 0;

  // Optional IMU
  bool          _imuPresent = false;
  unsigned long _lastImuMs  = 0;
  float         _lastAccSum = 1.0f;

  // Deferred Core-0 file/journal triggers
  volatile bool _brainDirty  = false;
  volatile bool _configDirty = false;
  bool          _hasJournalPending = false;
  char          _jKind[16] = {0};
  char          _jDet[64]  = {0};
  bool          _hasMacroReq = false;
  char          _macroReqName[24] = {0};
  bool          _macroReqLoop = false;

  void probeImu();
  void pollImu(unsigned long now);
  void updateHomeostasis(unsigned long now);
  void updateMood(unsigned long now);
  void buildContext(unsigned long now);
  void runCompanionAction(unsigned long now);
  void runExplorerTick(unsigned long now);
  void runGameTick(unsigned long now);
  void showGamePromptStep(uint8_t plate);
  void handleGamePlatePress(uint8_t plate, unsigned long now);
  void handleCompanionGesture(const TouchGesture& g, unsigned long now);
  void showMoodThought(unsigned long now);
  void emitIdleVocal(unsigned long now);
  void queueJournal(const char* kind, const char* detail);
  void startMacroByName(const char* name, bool loop);
};

extern BrainAi brain;
