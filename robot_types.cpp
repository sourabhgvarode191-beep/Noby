#include "robot_types.h"

// Action mapping (physical wiring in touch_pins.txt: Cheek=33, Head=4, Right=32, Left=15):
// After L<->R swap, then Cheek<->Right swap:
const uint8_t TOUCH_PINS[TOUCH_COUNT] = {
  TOUCH_PIN_LEFT,   // 0: GPIO 15 (T3) -> Cheek action
  TOUCH_PIN_HEAD,   // 1: GPIO 4  (T0) -> Head action
  TOUCH_PIN_CHEEK,  // 2: GPIO 33 (T8) -> Right action
  TOUCH_PIN_RIGHT   // 3: GPIO 32 (T9) -> Left action
};

const char* faceToName(FaceExpr f) {
  static const char* const names[FACE_COUNT] = {
    "Neutral", "Happy", "Giggle", "Love", "Wink", "Blink", "Sleepy", "Curious", "Surprised"
  };
  return (f < FACE_COUNT) ? names[f] : "Neutral";
}

const char* pageToName(OledPage p) {
  static const char* const names[PAGE_COUNT] = {
    "Clock", "Eyes", "Stopwatch", "Countdown", "Network",
    "Alarms", "Setup AP", "Alarm Ring", "Menu"
  };
  return (p < PAGE_COUNT) ? names[p] : "Clock";
}

const char* wakeReasonToName(WakeReasonId w) {
  switch (w) {
    case WAKE_POWERON:     return "Power/Boot";
    case WAKE_TOUCH:       return "Touch Plate";
    case WAKE_ALARM_TIMER: return "Alarm Timer";
    default:               return "Reset";
  }
}

const char* plateToName(uint8_t p) {
  static const char* const names[TOUCH_COUNT] = { "Cheek", "Head", "Right", "Left" };
  return (p < TOUCH_COUNT) ? names[p] : "?";
}
