#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Core Data Types, Enums, Config, Commands & Snapshot
// ============================================================================

#include "config.h"
#include <Arduino.h>

enum FaceExpr : uint8_t {
  FACE_NEUTRAL = 0,
  FACE_HAPPY,
  FACE_GIGGLE,
  FACE_LOVE,
  FACE_WINK,
  FACE_BLINK,
  FACE_SLEEPY,
  FACE_CURIOUS,
  FACE_SURPRISED,
  FACE_COUNT
};

enum OledPage : uint8_t {
  PAGE_CLOCK = 0,
  PAGE_FACE,
  PAGE_STOPWATCH,
  PAGE_COUNTDOWN,
  PAGE_NET,
  PAGE_ALARMS,
  PAGE_SETUP_AP,
  PAGE_ALARM_RING,
  PAGE_MENU,
  PAGE_COUNT
};

enum TouchGestureType : uint8_t {
  TG_NONE = 0,
  TG_PRESS,
  TG_RELEASE,
  TG_TAP,
  TG_DOUBLE_TAP,
  TG_HOLD_BACK,
  TG_RESET_TIMER,
  TG_CONNECT_WIFI,
  TG_FORCE_AP
};

enum SoundId : uint8_t {
  SND_NONE = 0,
  SND_HAPPY,
  SND_CONFIRM,
  SND_CLICK,
  SND_LAP_4MS,
  SND_ALARM_START,
  SND_ALARM_STOP,
  SND_COUNT
};

enum LedPattern : uint8_t {
  LED_PAT_OFF = 0,
  LED_PAT_BREATH,
  LED_PAT_TOUCH,
  LED_PAT_WIFI,
  LED_PAT_ALARM,
  LED_PAT_CALM
};

enum WakeReasonId : uint8_t {
  WAKE_POWERON = 0,
  WAKE_TOUCH,
  WAKE_ALARM_TIMER,
  WAKE_OTHER
};

struct TouchGesture {
  TouchGestureType type;
  uint8_t  plate;
  uint16_t holdMs;
};

struct WifiProfile {
  char ssid[33];
  char pass[65];
};

struct AlarmItem {
  bool    enabled;
  uint8_t hour24;
  uint8_t minute;
  uint8_t daysMask;
  char    label[16];
};

struct RobotConfig {
  char        robotName[20];
  char        apSsid[24];
  char        apPass[32];
  char        authPin[7];         // 6-digit per-device PIN (masked to clients)
  char        pingTarget[48];
  uint8_t     pingIntervalSec;
  char        speedUrl[96];
  int32_t     tzOffsetSec;
  char        ntpServer[48];
  uint16_t    sleepTimeoutSec;  // 0 = NEVER (default)
  uint8_t     oledContrast;
  bool        buzzerEnabled;      // OFF by default (lap=4ms & alarms always work)
  uint8_t     buzzerVolume;
  uint8_t     touchSensPct;
  bool        pinkLedOnTouch;     // Pink LED pulses on EVERY plate press
  bool        bleEnabled;         // Always-on BLE Nordic UART command service
  bool        invertMotors;
  bool        autoRoamEnabled;    // Autonomous idle personality
  bool        roamMoveEnabled;    // Allow tiny 15-30cm tank wiggles during roam
  bool        roamBuzzerEnabled;  // OFF by default (silent idle wake)
  bool        happyWiggleEnabled; // Gentle wiggle when happy (touch OR web!)
  bool        bootToEyes;         // false = 5s Clock splash -> Eyes
  uint16_t    roamIntervalMin;    // 1..180 min between autonomous check-ins
  uint16_t    roamMaxMovesDay;    // 0..200 cap per day
  uint8_t     motorMinPwmA;
  uint8_t     motorMinPwmB;
  int8_t      motorTrimA;
  int8_t      motorTrimB;
  uint8_t     maxSpeedPct;
  bool        firstBootDone;
};

enum CmdType : uint8_t {
  CMD_NONE = 0,
  CMD_DRIVE,
  CMD_STOP,
  CMD_SET_PAGE,
  CMD_SET_FACE,
  CMD_HAPPY,
  CMD_SAY,
  CMD_SW_TOGGLE,
  CMD_SW_LAP,
  CMD_SW_RESET,
  CMD_CD_SET,
  CMD_CD_TOGGLE,
  CMD_CD_RESET,
  CMD_ALARM_STOP,
  CMD_ALARM_TEST,
  CMD_ALARM_SAVE,
  CMD_FORCE_AP,
  CMD_CONNECT_WIFI,
  CMD_SLEEP_NOW,
  CMD_WAKE,
  CMD_CALIBRATE_TOUCH,
  CMD_APPLY_CONFIG,
  CMD_SYNC_NTP,
  CMD_PING_NOW,
  CMD_SPEEDTEST_WAN
};

struct CommandMsg {
  CmdType type;
  int32_t i1;
  int32_t i2;
  float   f1;
  char    text[48];
};

// RAM-only network diagnostics (speed is NEVER saved to flash)
struct NetDiagState {
  bool     pingOk;
  float    lastPingMs;
  float    avgPingMs;
  float    minPingMs;
  float    maxPingMs;
  uint8_t  lossPct;
  uint32_t pingSent;
  uint32_t pingRecv;
  char     pingIp[48];
  float    downMbps;
  float    upMbps;
  bool     speedRunning;
  uint32_t lastSpeedMs;
  char     speedStatus[24];
  // RAM-only history ring for live graph
  float    pingHist[DIAG_HIST_CAP];
  float    dlHist[DIAG_HIST_CAP];
  float    ulHist[DIAG_HIST_CAP];
  uint8_t  pingHistCount;
  uint8_t  pingHistPos;
  uint8_t  spdHistCount;
  uint8_t  spdHistPos;
};

struct NetSummary {
  bool     apMode;
  bool     staConnected;
  bool     staConnecting;
  int8_t   rssi;
  char     ssid[33];
  char     apIp[16];
  char     staIp[16];
  uint8_t  wsClients;
  bool     pingOk;
  float    lastPingMs;
  float    avgPingMs;
  uint8_t  lossPct;
  float    downMbps;
  float    upMbps;
  bool     speedRunning;
  char     pingTarget[48];
  char     speedStatus[24];
  uint32_t lastHttpActivityMs;
};

struct ClockSnapshot {
  int64_t  epoch;
  uint8_t  hour12;
  uint8_t  minute;
  uint8_t  second;
  bool     isPm;
  uint8_t  day;
  uint8_t  month;
  uint16_t year;
  uint8_t  wday;
  bool     ntpSynced;
  bool     timeValid;
  float    rtcScale;
  int32_t  lastErrMs;
  uint32_t syncCount;
  bool     alarmRinging;
  char     alarmLabel[16];
  bool     hasNextAlarm;
  uint8_t  nextAlarmH12;
  uint8_t  nextAlarmMin;
  bool     nextAlarmPm;
  bool     swRunning;
  uint32_t swElapsedMs;
  uint32_t swTotalLaps;
  uint32_t swLastLapMs;
  bool     cdRunning;
  bool     cdFinished;
  uint32_t cdRemainMs;
  uint32_t cdTotalMs;
  uint8_t  cdSetH;
  uint8_t  cdSetM;
  uint8_t  cdSetS;
};

struct RobotSnapshot {
  uint32_t     uptimeMs;
  uint32_t     freeHeap;
  uint16_t     cpuMhz;
  uint16_t     oledFps;
  uint16_t     sleepIdleRemainS;
  WakeReasonId wakeReason;

  OledPage     page;
  FaceExpr     face;
  bool         menuActive;
  bool         dimmed;
  bool         displayOff;
  bool         apMode;
  bool         chordActive;
  uint8_t      chordPct;
  char         chordHint[16];
  char         sayText[22];

  int8_t       leftCmd;
  int8_t       rightCmd;
  uint8_t      leftPwm;
  uint8_t      rightPwm;
  bool         manualDriving;

  bool         touchActive[TOUCH_COUNT];
  uint16_t     touchRaw[TOUCH_COUNT];
  uint16_t     touchBase[TOUCH_COUNT];

  bool         buzzerEnabled;
  bool         bleEnabled;
  bool         bleConnected;
  bool         autoRoamEnabled;
  uint16_t     roamMovesToday;
  uint16_t     roamMaxMovesDay;
  uint8_t      ledD2Duty;
  uint8_t      ledD12Duty;

  ClockSnapshot clk;
};

const char* faceToName(FaceExpr f);
const char* pageToName(OledPage p);
const char* wakeReasonToName(WakeReasonId w);
const char* plateToName(uint8_t p);

inline float clampF(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

inline int clampI(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

// Wrap-safe 32-bit millis() helpers; elapsedMs never underflows if since > now.
inline uint32_t elapsedMs(uint32_t now, uint32_t since) {
  int32_t diff = (int32_t)(now - since);
  return (diff > 0) ? (uint32_t)diff : 0UL;
}

inline bool timeReached(uint32_t now, uint32_t target) {
  return (int32_t)(now - target) >= 0;
}
