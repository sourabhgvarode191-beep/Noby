#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Crisp Non-Overlapping SSD1306 UI (30–60 cm Readable)
// ============================================================================

#include "robot_types.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#ifdef ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

enum MenuActionId : uint8_t {
  MA_NONE = 0,
  MA_GO_CLOCK,
  MA_GO_FACE,
  MA_GO_STOPWATCH,
  MA_GO_COUNTDOWN,
  MA_GO_ALARMS,
  MA_GO_NET,
  MA_RUN_SPEEDTEST,
  MA_RESET_SW,
  MA_RESET_CD,
  MA_TOGGLE_ROAM,
  MA_BLUETOOTH_INFO,
  MA_FORCE_AP,
  MA_SLEEP_NOW,
  MA_COUNT
};

class OledUi {
public:
  bool begin(const RobotConfig* cfg);
  void tick(unsigned long now, const RobotSnapshot& snap, const NetSummary& net, const AlarmItem alarms[MAX_ALARMS]);

  void setPage(OledPage p);
  OledPage getPage() const { return _page; }
  void enterMenu();
  void exitMenu();
  bool isMenuActive() const { return _menuActive; }
  void moveMenu(int delta);
  MenuActionId selectMenu();

  void setFace(FaceExpr expr, uint16_t holdMs = 1500);
  void setGaze(float gx, float gy, uint16_t holdMs = 1200);
  void showToast(const char* msg, uint16_t durMs = 1600);
  void setWakeSplash(unsigned long untilMs) { _wakeSplashUntil = untilMs; }
  bool isWakeSplashActive(unsigned long now) const { return !timeReached((uint32_t)now, (uint32_t)_wakeSplashUntil); }
  uint8_t getWakeSplashPct(unsigned long now) const;

  void applyContrast(uint8_t val);
  void setDimmed(bool dim);
  void powerOffForSleep();
  uint16_t getFps() const { return _fps; }
  FaceExpr getFace() const { return _curFace; }

private:
  Adafruit_SSD1306 _disp{SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1};
  const RobotConfig* _cfg = nullptr;
  bool _ok = false;
  bool _dimmed = false;
  bool _off = false;
  uint8_t _appliedContrast = 0;

  OledPage _page = PAGE_CLOCK;
  bool     _menuActive = false;
  uint8_t  _menuCursor = 0;

  // Eyes rig
  FaceExpr      _baseFace = FACE_NEUTRAL;
  FaceExpr      _ovrFace  = FACE_NEUTRAL;
  FaceExpr      _curFace  = FACE_NEUTRAL;
  unsigned long _ovrUntil = 0;
  unsigned long _nextBlink = 0;
  unsigned long _blinkUntil = 0;
  float _eyeH = 30.0f, _eyeW = 28.0f, _eyeR = 8.0f;
  float _gazeX = 0.0f, _gazeY = 0.0f;
  float _gazeTgtX = 0.0f, _gazeTgtY = 0.0f;
  unsigned long _gazeHoldUntil = 0;
  unsigned long _nextWander = 0;

  // Wake splash & brief toast
  unsigned long _wakeSplashUntil = 0;
  bool          _toastActive = false;
  char          _toastText[22] = {0};
  unsigned long _toastUntil = 0;

  // FPS
  uint16_t _fps = 0;
  uint16_t _frames = 0;
  unsigned long _fpsWinMs = 0;

  // Dirty-frame buffer cache (skip redundant I2C transfers)
  uint8_t _prevBuf[SCREEN_WIDTH * SCREEN_HEIGHT / 8];
  bool _prevBufValid = false;

  // Async TX handoff: flushIfDirty() (Core 1 loop) snapshots _disp's buffer
  // into _txBuf and signals _txSem; the low-priority render task owns the
  // blocking ~23 ms I2C transfer, so loop() never calls _disp.display().
  uint8_t _txBuf[SCREEN_WIDTH * SCREEN_HEIGHT / 8];
  volatile bool _txPending = false;
  volatile bool _stopTask = false;
#ifdef ESP32
  SemaphoreHandle_t _txSem = nullptr;     // binary: frame ready
  SemaphoreHandle_t _i2cMutex = nullptr;  // serializes Wire: render task vs loop commands
  portMUX_TYPE _txMux = portMUX_INITIALIZER_UNLOCKED;  // guards _txBuf/_txPending snapshot
  TaskHandle_t _txTask = nullptr;
  static void oledTaskEntry(void* arg);
  void runTxLoop();
  void writeFrame(const uint8_t* buf);
#endif

  void flushIfDirty();
  void drawSignalBars(int x, int y, bool connected, int8_t rssi);
  void drawBellIcon(int x, int y);
  void drawClockPage(unsigned long now, const ClockSnapshot& clk, const NetSummary& net);
  void drawFacePage(unsigned long now, const RobotSnapshot& snap);
  void drawStopwatchPage(const ClockSnapshot& clk);
  void drawCountdownPage(const ClockSnapshot& clk);
  void drawNetPage(const NetSummary& net);
  void drawAlarmsPage(const AlarmItem alarms[MAX_ALARMS]);
  void drawSetupApPage(const NetSummary& net);
  void drawAlarmRingPage(unsigned long now, const ClockSnapshot& clk);
  void drawMenuPage();
  void drawChordBar(const RobotSnapshot& snap);
  void drawToast(unsigned long now);
  int _ox = 0;
  int _oy = 0;
};

extern OledUi oledUi;
