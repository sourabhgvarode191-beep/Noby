#pragma once

#include "config.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>

// ================================================================
//  OLED face renderer + text message overlay
// ================================================================

enum FaceEmotion {
  FACE_NEUTRAL, FACE_HAPPY, FACE_ANGRY, FACE_SAD,
  FACE_SURPRISED, FACE_BLINK, FACE_LOVE, FACE_WINK,
  FACE_SLEEPY, FACE_COOL, FACE_CUTE, FACE_SCARED,
  FACE_DREAMING, FACE_DEAD, FACE_SUSPICIOUS,
  FACE_EXCITED, FACE_POUT, FACE_AWAKE
};

extern Adafruit_SSD1306 display;
extern FaceEmotion faceEmotion;
extern FaceEmotion baseEmotion;
extern unsigned long emotionUntil;
extern bool screensaverActive;

void faceBegin();
void setFace(FaceEmotion e, unsigned int ms = 1200);
void triggerBlink(unsigned int ms = 150);
void updateFace();
void wakeScreensaver();

// Text message mode (short canned phrases on OLED)
void maybeShowTextMessage();
void forceTextMessage(const char* msg, unsigned long durationMs = 2500);

String emotionToString(FaceEmotion e);
