#pragma once

// ============================================================================
//  NobyOS 2.0 — 400 kHz I2C SSD1306 Engine: Vector Eyes + Small-Text HUD
// ============================================================================

#include "robot_types.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>

// Menu action callback emitted to Brain/Core1 when user activates an item via Touch Menu
enum MenuActionId : uint8_t {
  MA_NONE = 0,
  MA_NEXT_MODE,
  MA_RUN_MACRO,
  MA_TOGGLE_HUD,
  MA_TOGGLE_SOUND,
  MA_TOGGLE_INVERT,
  MA_CALIBRATE_TOUCH,
  MA_SLEEP_NOW
};

class OledUi {
public:
  bool begin(const RobotConfig* cfg);
  void tick35ms(unsigned long now, const RobotSnapshot& snap, const NetSummary& net);

  // Face & gaze control
  void setFace(FaceExpr expr, uint16_t holdMs = 1400);
  void triggerBlink(uint16_t ms = 140);
  void setGazeTarget(float gx, float gy, uint16_t holdMs = 0);
  void showBootScreen(const char* line1, const char* line2);

  // Small-text speech / card overlay
  void say(const char* text, uint16_t durMs = 2800, FaceExpr withExpr = FACE_COUNT);
  void clearText();
  const char* activeText() const { return _textActive ? _textBuf : ""; }

  // Pages & On-Robot Menu
  void setPage(OledPage p);
  OledPage getPage() const { return _page; }
  void enterMenu();
  void exitMenu();
  bool isMenuActive() const { return _menuActive; }

  // Returns true if touch gesture was consumed by menu/page UI
  bool handleTouchForUi(const TouchGesture& g, MenuActionId& outAction, char* outArg, size_t argLen);

  // Power / Burn-in control
  void wake();
  void setDimmed(bool dim);
  void setDisplayOff(bool off);
  bool isDisplayOff() const { return _displayOff; }
  uint16_t getFps() const { return _fps; }
  FaceExpr getCurrentFace() const { return _curShownExpr; }

  // Macro name list cache (refreshed by Core 0 / startup)
  void setMacroNames(const String names[], int count);

private:
  struct EyeRig {
    float w, h, r;
    float lidTop, lidBot;
    float slant;       // + inner down (angry), - outer down (sad)
    float pupilR;
    float lookX, lookY;
  };

  Adafruit_SSD1306 _disp{SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1};
  const RobotConfig* _cfg = nullptr;
  bool _ok = false;

  FaceExpr      _baseExpr = FACE_NEUTRAL;
  FaceExpr      _ovrExpr  = FACE_NEUTRAL;
  FaceExpr      _curShownExpr = FACE_NEUTRAL;
  unsigned long _ovrUntil = 0;
  unsigned long _blinkUntil = 0;
  unsigned long _nextAutoBlink = 0;

  EyeRig _curRig;
  float  _gazeX = 0, _gazeY = 0;
  float  _gazeTgtX = 0, _gazeTgtY = 0;
  unsigned long _gazeHoldUntil = 0;
  unsigned long _nextWander = 0;
  float  _breathPhase = 0;

  // Small text speech / card state
  bool          _textActive = false;
  char          _textBuf[64] = {0};
  unsigned long _textUntil = 0;

  // Pages & menu
  OledPage _page = PAGE_FACE;
  bool     _menuActive = false;
  uint8_t  _menuCursor = 0;
  uint8_t  _macroPickIdx = 0;
  char     _macroNames[8][24];
  uint8_t  _macroCount = 0;

  // Power & FPS
  bool     _dimmed = false;
  bool     _displayOff = false;
  uint16_t _fps = 0;
  uint16_t _frameCounter = 0;
  unsigned long _fpsWindowMs = 0;

  void setContrast(uint8_t val);
  EyeRig targetRigForExpr(FaceExpr e) const;
  FaceExpr resolveExpr(unsigned long now, const RobotSnapshot& snap);
  void drawTopHud(const RobotSnapshot& snap, const NetSummary& net);
  void drawFaceView(FaceExpr expr, const RobotSnapshot& snap, bool compactForSpeech);
  void drawSpeechBar(const char* text);
  void drawMultiLineNote(FaceExpr expr, const char* text);
  void drawNetPage(const RobotSnapshot& snap, const NetSummary& net);
  void drawBrainPage(const RobotSnapshot& snap);
  void drawIoPage(const RobotSnapshot& snap);
  void drawMenuPage(const RobotSnapshot& snap);
  void drawBar(int x, int y, int w, int h, int pct);
};

extern OledUi oledUi;
