#pragma once

// ============================================================================
//  NobyOS 2.0 — Core Data Types, Enums, Commands & Telemetry Snapshot
// ============================================================================

#include "config.h"
#include <Arduino.h>

enum RobotMode : uint8_t {
  MODE_COMPANION = 0,
  MODE_EXPLORER  = 1,
  MODE_SENTRY    = 2,
  MODE_GAME      = 3,
  MODE_MACRO     = 4,
  MODE_COUNT
};

enum MoodId : uint8_t {
  MOOD_EUPHORIC = 0,
  MOOD_HAPPY,
  MOOD_PLAYFUL,
  MOOD_CURIOUS,
  MOOD_CONTENT,
  MOOD_CALM,
  MOOD_BORED,
  MOOD_LONELY,
  MOOD_ANXIOUS,
  MOOD_JEALOUS,
  MOOD_ANGRY,
  MOOD_SCARED,
  MOOD_SAD,
  MOOD_SLEEPY,
  MOOD_DREAMING,
  MOOD_SURPRISED,
  MOOD_COUNT
};

enum FaceExpr : uint8_t {
  FACE_NEUTRAL = 0,
  FACE_HAPPY,
  FACE_ANGRY,
  FACE_SAD,
  FACE_SURPRISED,
  FACE_BLINK,
  FACE_LOVE,
  FACE_WINK,
  FACE_SLEEPY,
  FACE_COOL,
  FACE_CUTE,
  FACE_SCARED,
  FACE_DREAMING,
  FACE_SUSPICIOUS,
  FACE_EXCITED,
  FACE_POUT,
  FACE_AWAKE,
  FACE_ALERT,
  FACE_COUNT
};

enum TouchGestureType : uint8_t {
  TG_NONE = 0,
  TG_PRESS,
  TG_RELEASE,
  TG_TAP,
  TG_DOUBLE_TAP,
  TG_TRIPLE_TAP,
  TG_LONG_HOLD,
  TG_DEEP_HOLD,
  TG_RAPID_POKE,
  TG_SWIPE_FWD,
  TG_SWIPE_REV,
  TG_CHORD_PINCH,
  TG_CHORD_HUG
};

enum SoundId : uint8_t {
  SND_NONE = 0,
  SND_WAKE,
  SND_HAPPY,
  SND_LOVE,
  SND_CURIOUS,
  SND_PLAYFUL,
  SND_SURPRISED,
  SND_ANGRY,
  SND_SCARED,
  SND_SAD,
  SND_SLEEPY,
  SND_CLICK,
  SND_CONFIRM,
  SND_ALARM,
  SND_GAME_STEP0,
  SND_GAME_STEP1,
  SND_GAME_STEP2,
  SND_GAME_STEP3,
  SND_GAME_WIN,
  SND_GAME_FAIL,
  SND_REWARD_UP,
  SND_REWARD_DN,
  SND_COUNT
};

enum LedPattern : uint8_t {
  LED_PAT_OFF = 0,
  LED_PAT_BREATH,
  LED_PAT_HEARTBEAT,
  LED_PAT_SPARKLE,
  LED_PAT_TOUCH,
  LED_PAT_ALERT,
  LED_PAT_GAME,
  LED_PAT_CALM
};

enum AutoActionId : uint8_t {
  ACT_EXPLORE = 0,
  ACT_NUDGE,
  ACT_SPIN,
  ACT_DANCE,
  ACT_PEEK,
  ACT_PURR,
  ACT_CHIRP,
  ACT_RETREAT,
  ACT_COUNT
};

enum OledPage : uint8_t {
  PAGE_FACE = 0,
  PAGE_NET,
  PAGE_BRAIN,
  PAGE_IO,
  PAGE_MENU,
  PAGE_COUNT
};

struct TouchGesture {
  TouchGestureType type;
  uint8_t plate;      // 0..3 or bitmask for chords
  uint16_t holdMs;
};

struct MacroStep {
  int8_t   left;      // -100..100
  int8_t   right;     // -100..100
  uint16_t durMs;
  uint8_t  face;      // FaceExpr
  uint8_t  sound;     // SoundId
  uint8_t  led;       // LedPattern
  char     text[22];  // Optional short OLED caption
};

struct MacroDef {
  char      name[24];
  uint8_t   stepCount;
  bool      loop;
  MacroStep steps[MAX_MACRO_STEPS];
};

struct RobotConfig {
  char     robotName[20];
  char     apSsid[24];
  char     apPass[32];
  char     staSsid[33];
  char     staPass[65];
  bool     invertMotors;
  uint8_t  motorMinPwmA;     // deadband compensation 0..140
  uint8_t  motorMinPwmB;
  int8_t   motorTrimA;       // -30..+30 %
  int8_t   motorTrimB;       // -30..+30 %
  uint8_t  maxSpeedPct;      // 30..100 %
  bool     buzzerEnabled;
  uint8_t  buzzerVolume;     // 10..100 %
  bool     hudEnabled;
  uint8_t  screensaverMin;   // 1..30 min
  uint8_t  touchSensPct;     // 48..92 %
  bool     autoExplore;
  bool     groqEnabled;
  bool     groqAutoThought;
  char     groqModel[40];
  char     groqApiKey[72];
};

struct RobotStats {
  uint32_t lifetimeInteractions;
  uint32_t totalTrainSteps;
  uint32_t sentryTriggers;
  uint16_t gameHighScore;
  float    avgHappiness;
  float    avgAffection;
};

// Command queue messages from Core 0 (Web/WS/Serial) -> Core 1
enum CmdType : uint8_t {
  CMD_NONE = 0,
  CMD_DRIVE,          // i1=x(-100..100), i2=y(-100..100)
  CMD_RAW_TANK,       // i1=left(-100..100), i2=right(-100..100), f1=durMs
  CMD_STOP,
  CMD_SET_MODE,       // i1=RobotMode
  CMD_SET_FACE,       // i1=FaceExpr, i2=durMs
  CMD_SAY,            // text=msg, i1=durMs, i2=FaceExpr (or 255 keep)
  CMD_PLAY_SOUND,     // i1=SoundId
  CMD_PLAY_TONE,      // i1=freq, i2=durMs
  CMD_PLAY_RTTTL,     // text=rtttl or preset name
  CMD_REWARD,         // f1=reward (-1.0..+1.0)
  CMD_PET,
  CMD_TICKLE,
  CMD_BLINK,
  CMD_CALIBRATE_TOUCH,
  CMD_SET_PAGE,       // i1=OledPage
  CMD_LED_TOGGLE,     // i1=0(D2)|1(D12)
  CMD_BUZZER_TOGGLE,
  CMD_RUN_MACRO,      // text=macro name, i1=loop(0/1)
  CMD_BUILTIN_SEQ,    // i1=BuiltinSeq
  CMD_WAKE,
  CMD_SLEEP_NOW,
  CMD_APPLY_CONFIG,
  CMD_RESET_BRAIN
};

struct CommandMsg {
  CmdType type;
  int32_t i1;
  int32_t i2;
  float   f1;
  char    text[64];
};

struct NetSummary {
  bool    staConnected;
  char    apIp[16];
  char    staIp[16];
  uint8_t wsClients;
  bool    groqReady;
  bool    groqBusy;
  char    groqStatus[24];
};

// Thread-safe snapshot read by Core 0 (WebSocket, REST, Serial)
struct RobotSnapshot {
  uint32_t uptimeMs;
  uint32_t freeHeap;
  uint16_t ctrlHz;
  uint16_t oledFps;

  RobotMode mode;
  MoodId    mood;
  FaceExpr  face;
  OledPage  oledPage;
  bool      menuActive;
  bool      sleeping;
  bool      dreaming;
  bool      screensaver;
  bool      imuPresent;
  bool      calibratingTouch;

  // Emotional axes 0..1
  float happiness;
  float anger;
  float fear;
  float curiosity;
  float energy;
  float loneliness;
  float boredom;
  float affection;

  // Motors
  int8_t  leftCmd;      // -100..100
  int8_t  rightCmd;     // -100..100
  uint8_t leftPwm;
  uint8_t rightPwm;
  bool    manualDriving;

  // Touch
  bool     touchActive[TOUCH_COUNT];
  uint16_t touchRaw[TOUCH_COUNT];
  uint16_t touchBase[TOUCH_COUNT];
  uint8_t  touchIntensity[TOUCH_COUNT]; // 0..100

  // Audio & LEDs
  bool     buzzerOn;
  uint8_t  ledD2Duty;
  uint8_t  ledD12Duty;

  // AI & Game
  int8_t   lastAction;
  float    lastActionScore;
  float    actionProbs[ACT_COUNT];
  char     lastActionWhy[36];
  char     activeText[48];
  char     activeMacro[24];
  uint16_t gameScore;
  uint16_t gameHighScore;
  uint32_t lifetimeInteractions;
  uint32_t trainSteps;
  uint32_t sentryTriggers;
};

// Shared string converters
const char* modeToName(RobotMode m);
const char* modeToShort(RobotMode m);
const char* moodToName(MoodId m);
const char* faceToName(FaceExpr f);
const char* actionToName(AutoActionId a);
const char* gestureToName(TouchGestureType g);

inline float clampF(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

inline int clampI(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
