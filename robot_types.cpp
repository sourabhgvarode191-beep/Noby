#include "robot_types.h"
#include <string.h>

const uint8_t TOUCH_PINS[TOUCH_COUNT] = {
  TOUCH_PIN_0, TOUCH_PIN_1, TOUCH_PIN_2, TOUCH_PIN_3
};

const char* modeToName(RobotMode m) {
  static const char* const kNames[MODE_COUNT] = {
    "COMPANION", "EXPLORER", "SENTRY", "GAME", "MACRO"
  };
  return (m < MODE_COUNT) ? kNames[m] : "UNKNOWN";
}

const char* modeToShort(RobotMode m) {
  static const char* const kShort[MODE_COUNT] = {
    "CMP", "EXP", "SNT", "GAM", "MCR"
  };
  return (m < MODE_COUNT) ? kShort[m] : "???";
}

const char* moodToName(MoodId m) {
  static const char* const kNames[MOOD_COUNT] = {
    "EUPHORIC", "HAPPY", "PLAYFUL", "CURIOUS", "CONTENT", "CALM",
    "BORED", "LONELY", "ANXIOUS", "JEALOUS", "ANGRY", "SCARED",
    "SAD", "SLEEPY", "DREAMING", "SURPRISED"
  };
  return (m < MOOD_COUNT) ? kNames[m] : "CALM";
}

const char* faceToName(FaceExpr f) {
  static const char* const kNames[FACE_COUNT] = {
    "NEUTRAL", "HAPPY", "ANGRY", "SAD", "SURPRISED", "BLINK",
    "LOVE", "WINK", "SLEEPY", "COOL", "CUTE", "SCARED",
    "DREAMING", "SUSPICIOUS", "EXCITED", "POUT", "AWAKE", "ALERT"
  };
  return (f < FACE_COUNT) ? kNames[f] : "NEUTRAL";
}

const char* actionToName(AutoActionId a) {
  static const char* const kNames[ACT_COUNT] = {
    "explore", "nudge", "spin", "dance", "peek", "purr", "chirp", "retreat"
  };
  return (a < ACT_COUNT) ? kNames[a] : "none";
}

const char* gestureToName(TouchGestureType g) {
  switch (g) {
    case TG_PRESS:       return "PRESS";
    case TG_RELEASE:     return "RELEASE";
    case TG_TAP:         return "TAP";
    case TG_DOUBLE_TAP:  return "DOUBLE_TAP";
    case TG_TRIPLE_TAP:  return "TRIPLE_TAP";
    case TG_LONG_HOLD:   return "LONG_HOLD";
    case TG_DEEP_HOLD:   return "DEEP_HOLD";
    case TG_RAPID_POKE:  return "RAPID_POKE";
    case TG_SWIPE_FWD:   return "SWIPE_FWD";
    case TG_SWIPE_REV:   return "SWIPE_REV";
    case TG_CHORD_PINCH: return "CHORD_PINCH";
    case TG_CHORD_HUG:   return "CHORD_HUG";
    default:             return "NONE";
  }
}
