#include "web_api.h"
#include "web_ui.h"
#include "personality.h"
#include "motors.h"
#include "face.h"
#include "touch.h"
#include "learner.h"
#include "memory_store.h"
#include "config.h"
#include <Preferences.h>

// Externs from main
extern bool statusLedState;
extern bool pinkLedState;
extern bool pinkLedAutoOff;
extern unsigned long lastPinkLedOff;
extern bool buzzerEnabled;
extern bool buzzerOn;
extern unsigned long buzzerUntil;
void applyLeds();
void beep(unsigned int freq = 2200, unsigned int ms = 120);
void playHappySound();
void playLoveSound();
void playSleepySound();
void playSurprisedSound();

static void sendOk(WebServer& server) {
  server.send(200, "text/plain", "OK");
}

static void sendStatus(WebServer& server) {
  String j = "{";
  j += "\"uptime\":" + String(millis()) + ",";
  j += "\"buzzerEnabled\":" + String(buzzerEnabled ? "true" : "false") + ",";
  j += "\"d2\":" + String(statusLedState ? "true" : "false") + ",";
  j += "\"d12\":" + String(pinkLedState ? "true" : "false") + ",";
  j += "\"emotion\":\"" + emotionToString(faceEmotion) + "\",";
  j += "\"joyX\":" + String(joyX) + ",\"joyY\":" + String(joyY) + ",";
  j += "\"motorA\":\"" + dirToString(motorAState) + "\",\"motorB\":\"" + dirToString(motorBState) + "\",";
  j += "\"motorASpeed\":" + String(motorASpeed) + ",\"motorBSpeed\":" + String(motorBSpeed) + ",";
  j += "\"touchStates\":[";
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    j += (touchState[i] ? "true" : "false");
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "],";
  j += "\"touchValues\":[";
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    j += String(touchRawValues[i]);
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "],";
  j += "\"touchThresholds\":[";
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) {
    j += String(touchThreshold[i]);
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "],";
  j += "\"soul\":{\"mood\":\"" + soul.moodToString() + "\",";
  j += "\"happiness\":" + String(soul.happiness, 2) + ",\"anger\":" + String(soul.anger, 2) + ",";
  j += "\"fear\":" + String(soul.fear, 2) + ",\"curiosity\":" + String(soul.curiosity, 2) + ",";
  j += "\"energy\":" + String(soul.energy, 2) + ",\"boredom\":" + String(soul.boredom, 2) + ",";
  j += "\"loneliness\":" + String(soul.loneliness, 2) + ",\"affection\":" + String(soul.affection, 2) + ",";
  j += "\"totalInteractions\":" + String(soul.totalInteractions) + ",";
  j += "\"isSleeping\":" + String(soul.isSleeping ? "true" : "false") + ",";
  j += "\"isDreaming\":" + String(soul.isDreaming ? "true" : "false") + "},";
  j += "\"learner\":{\"trainSteps\":" + String(learner.trainSteps) + ",";
  j += "\"preferred\":" + String(learner.lastPreferred) + ",";
  j += "\"eventCount\":" + String((unsigned)memory.count) + "}";
  j += "}";
  server.send(200, "application/json", j);
}

void setupWebRoutes(WebServer& server) {
  server.on("/", HTTP_GET, [&server]() {
    server.send(200, "text/html", getWebPage());
  });

  server.on("/status", HTTP_GET, [&server]() { sendStatus(server); });

  server.on("/api/drive", HTTP_GET, [&server]() {
    int x = server.hasArg("x") ? server.arg("x").toInt() : 0;
    int y = server.hasArg("y") ? server.arg("y").toInt() : 0;
    setTankDrive(x, y);
    if (abs(x) > 10 || abs(y) > 10) {
      soul.lastInteractionTime = millis();
      wakeScreensaver();
      soul.boredom = clampF(soul.boredom - 0.05f, 0, 1);
    }
    sendOk(server);
  });

  server.on("/api/stop", HTTP_GET, [&server]() {
    stopMotors();
    sendOk(server);
  });

  server.on("/api/beep", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    beep(2200, 120);
    sendOk(server);
  });

  server.on("/api/blink", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    triggerBlink(150);
    sendOk(server);
  });

  server.on("/api/calibrate", HTTP_GET, [&server]() {
    calibrateTouch();
    sendOk(server);
  });

  server.on("/api/buzzer/toggle", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    buzzerEnabled = !buzzerEnabled;
    Preferences prefs;
    prefs.begin("noby", false);
    prefs.putBool("buzzerOn", buzzerEnabled);
    prefs.end();
    if (!buzzerEnabled && buzzerOn) {
      noTone(BUZZER_PIN);
      buzzerOn = false;
    }
    sendOk(server);
  });

  server.on("/api/pet", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    soul.happiness = clampF(soul.happiness + 0.2f, 0, 1);
    soul.affection = clampF(soul.affection + 0.15f, 0, 1);
    soul.loneliness = clampF(soul.loneliness - 0.2f, 0, 1);
    setFace(FACE_CUTE, 2000);
    playLoveSound();
    pinkLedState = true;
    pinkLedAutoOff = true;
    lastPinkLedOff = millis() + 800;
    applyLeds();
    // Train positive
    float feats[LEARNER_INPUT_DIM];
    learner.buildFeatures(feats, memory.recentTouchIntensity(), 0, false, memory.recentDualTouchRate(), memory.recentLongPetRate());
    learner.train(feats, 2, 0.7f);
    sendOk(server);
  });

  server.on("/api/tickle", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    soul.happiness = clampF(soul.happiness + 0.15f, 0, 1);
    soul.curiosity = clampF(soul.curiosity + 0.1f, 0, 1);
    setFace(FACE_EXCITED, 1500);
    beep(2500, 50); delay(80); beep(3000, 50); delay(80); beep(2500, 50);
    setMotorA(FORWARD, 120);
    setMotorB(REVERSE, 120);
    soul.currentAutoAction = Personality::AUTO_SPIN;
    soul.autoActionUntil = millis() + 300;
    pinkLedState = true;
    pinkLedAutoOff = true;
    lastPinkLedOff = millis() + 600;
    applyLeds();
    sendOk(server);
  });

  // Face routes
  auto faceRoute = [&server](const char* path, FaceEmotion fe, float dh, float da, float df, float dc, float daf) {
    server.on(path, HTTP_GET, [&server, fe, dh, da, df, dc, daf]() {
      soul.lastInteractionTime = millis();
      wakeScreensaver();
      setFace(fe, 1500);
      soul.happiness = clampF(soul.happiness + dh, 0, 1);
      soul.anger = clampF(soul.anger + da, 0, 1);
      soul.fear = clampF(soul.fear + df, 0, 1);
      soul.curiosity = clampF(soul.curiosity + dc, 0, 1);
      soul.affection = clampF(soul.affection + daf, 0, 1);
      pinkLedState = true;
      pinkLedAutoOff = true;
      lastPinkLedOff = millis() + 500;
      applyLeds();
      sendOk(server);
    });
  };
  faceRoute("/api/face/happy",     FACE_HAPPY,     0.10f, 0,     0,     0,    0);
  faceRoute("/api/face/angry",     FACE_ANGRY,     0,     0.10f, 0,     0,    0);
  faceRoute("/api/face/surprised", FACE_SURPRISED, 0,     0,     0.05f, 0.05f,0);
  faceRoute("/api/face/sad",       FACE_SAD,      -0.10f, 0,     0,     0,    0);
  faceRoute("/api/face/love",      FACE_LOVE,      0.10f, 0,     0,     0,    0.20f);
  faceRoute("/api/face/scared",    FACE_SCARED,    0,     0,     0.15f, 0,    0);
  faceRoute("/api/face/suspicious",FACE_SUSPICIOUS,0,     0,     0,     0.10f,0);
  faceRoute("/api/face/excited",   FACE_EXCITED,   0.15f, 0,     0,     0,    0);

  server.on("/api/face/wink", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    setFace(FACE_WINK, 1500); beep(2200, 80); sendOk(server);
  });
  server.on("/api/face/sleepy", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    setFace(FACE_SLEEPY, 1500); playSleepySound(); sendOk(server);
  });
  server.on("/api/face/cool", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    setFace(FACE_COOL, 1500); beep(1000, 60); sendOk(server);
  });
  server.on("/api/face/cute", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    setFace(FACE_CUTE, 1500);
    soul.affection = clampF(soul.affection + 0.1f, 0, 1);
    beep(2500, 60); delay(60); beep(3000, 80); sendOk(server);
  });

  server.on("/api/led/d2/toggle", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    statusLedState = !statusLedState; applyLeds(); sendOk(server);
  });
  server.on("/api/led/d12/toggle", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis(); wakeScreensaver();
    pinkLedState = !pinkLedState; pinkLedAutoOff = false; applyLeds(); sendOk(server);
  });

  // NEW: Reset learned memory
  server.on("/api/memory/reset", HTTP_GET, [&server]() {
    soul.lastInteractionTime = millis();
    wakeScreensaver();
    memory.resetAll();
    sendOk(server);
  });

  // Export full learning state for offline analysis / improvement
  server.on("/api/export/learning", HTTP_GET, [&server]() {
    String j = "{";
    j += "\"version\":2,";
    j += "\"uptime\":" + String(millis()) + ",";
    j += "\"trainSteps\":" + String(learner.trainSteps) + ",";
    j += "\"lastPreferred\":" + String(learner.lastPreferred) + ",";

    // Traits
    j += "\"traits\":{";
    j += "\"avgHappiness\":" + String(memory.traits.avgHappiness, 3) + ",";
    j += "\"avgAnger\":" + String(memory.traits.avgAnger, 3) + ",";
    j += "\"avgAffection\":" + String(memory.traits.avgAffection, 3) + ",";
    j += "\"lifetimeInteractions\":" + String(memory.traits.lifetimeInteractions) + ",";
    j += "\"annoyedByDualTouch\":" + String(memory.traits.annoyedByDualTouch) + ",";
    j += "\"prefersPetting\":" + String(memory.traits.prefersPetting);
    j += "},";

    // Current soul snapshot
    j += "\"soul\":{";
    j += "\"mood\":\"" + soul.moodToString() + "\",";
    j += "\"happiness\":" + String(soul.happiness, 3) + ",";
    j += "\"anger\":" + String(soul.anger, 3) + ",";
    j += "\"fear\":" + String(soul.fear, 3) + ",";
    j += "\"curiosity\":" + String(soul.curiosity, 3) + ",";
    j += "\"energy\":" + String(soul.energy, 3) + ",";
    j += "\"loneliness\":" + String(soul.loneliness, 3) + ",";
    j += "\"boredom\":" + String(soul.boredom, 3) + ",";
    j += "\"affection\":" + String(soul.affection, 3) + ",";
    j += "\"totalInteractions\":" + String(soul.totalInteractions);
    j += "},";

    // Weights as nested arrays (int8)
    j += "\"weights\":{";
    j += "\"w1\":[";
    for (int h = 0; h < LEARNER_HIDDEN_DIM; h++) {
      j += "[";
      for (int i = 0; i < LEARNER_INPUT_DIM; i++) {
        j += String(learner.w1[h][i]);
        if (i + 1 < LEARNER_INPUT_DIM) j += ",";
      }
      j += "]";
      if (h + 1 < LEARNER_HIDDEN_DIM) j += ",";
    }
    j += "],\"b1\":[";
    for (int h = 0; h < LEARNER_HIDDEN_DIM; h++) {
      j += String(learner.b1[h]);
      if (h + 1 < LEARNER_HIDDEN_DIM) j += ",";
    }
    j += "],\"w2\":[";
    for (int o = 0; o < LEARNER_OUTPUT_DIM; o++) {
      j += "[";
      for (int h = 0; h < LEARNER_HIDDEN_DIM; h++) {
        j += String(learner.w2[o][h]);
        if (h + 1 < LEARNER_HIDDEN_DIM) j += ",";
      }
      j += "]";
      if (o + 1 < LEARNER_OUTPUT_DIM) j += ",";
    }
    j += "],\"b2\":[";
    for (int o = 0; o < LEARNER_OUTPUT_DIM; o++) {
      j += String(learner.b2[o]);
      if (o + 1 < LEARNER_OUTPUT_DIM) j += ",";
    }
    j += "]},";

    // Recent events (up to last 100 to keep payload reasonable)
    j += "\"events\":[";
    int maxEv = memory.count < 100 ? (int)memory.count : 100;
    for (int n = 0; n < maxEv; n++) {
      size_t idx = (memory.head + EVENT_LOG_SIZE - 1 - n) % EVENT_LOG_SIZE;
      const Event& e = memory.ring[idx];
      j += "{\"t\":" + String(e.timestamp);
      j += ",\"mask\":" + String(e.touchMask);
      j += ",\"mood\":" + String(e.mood);
      j += ",\"action\":" + String(e.action);
      j += ",\"reward\":" + String(e.rewardQ / 100.0f, 2) + "}";
      if (n + 1 < maxEv) j += ",";
    }
    j += "]";
    j += "}";

    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", j);
  });

}
