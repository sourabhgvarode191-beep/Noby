/*
 * Noby — ESP32 robot with onboard adaptive learning
 *
 * Board: ESP32 Dev Module (or any ESP32 with enough flash)
 * Partition: Default (or Minimal SPIFFS / No OTA) — NVS is used for
 *            long-term memory; a few KB is sufficient.
 *
 * Required libraries (Library Manager):
 *   - Adafruit GFX Library
 *   - Adafruit SSD1306
 *   (WiFi, WebServer, Wire, Preferences are part of the ESP32 core)
 */

#include "config.h"
#include "personality.h"
#include "motors.h"
#include "face.h"
#include "touch.h"
#include "learner.h"
#include "memory_store.h"
#include "web_ui.h"
#include "web_api.h"

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

// ---- Global state shared across modules ----
WebServer server(80);

bool statusLedState = false;
bool pinkLedState   = false;
bool pinkLedAutoOff = false;
unsigned long lastPinkLedOff = 0;

bool buzzerEnabled = true;
bool buzzerOn = false;
unsigned long buzzerUntil = 0;

unsigned long lastConsciousnessTick = 0;
unsigned long lastMemorySave = 0;
unsigned long lastTextCheck = 0;

// ================================================================
//  Sound / LED helpers
// ================================================================
void applyLeds() {
  digitalWrite(STATUS_LED_PIN, statusLedState ? HIGH : LOW);
  digitalWrite(PINK_LED_PIN,   pinkLedState   ? HIGH : LOW);
}

void beep(unsigned int freq, unsigned int ms) {
  if (!buzzerEnabled) {
    if (buzzerOn) { noTone(BUZZER_PIN); buzzerOn = false; }
    return;
  }
  buzzerUntil = millis() + ms;
  buzzerOn = true;
  tone(BUZZER_PIN, freq);
}

void updateBuzzer() {
  if (buzzerOn && millis() >= buzzerUntil) {
    noTone(BUZZER_PIN);
    buzzerOn = false;
  }
}

void playHappySound()    { beep(1319, 80); delay(100); beep(1568, 80); delay(100); beep(2093, 140); }
void playSadSound()      { beep(440, 300); }
void playAngrySound()    { beep(150, 400); }
void playSurprisedSound(){ beep(3500, 60); }
void playCuriousSound()  { beep(1800, 60); delay(80); beep(2400, 100); }
void playSleepySound()   { beep(200, 500); }
void playWakeUpSound()   { beep(800, 60); delay(70); beep(1200, 60); delay(70); beep(1800, 100); }
void playLoveSound()     { beep(1047, 100); delay(80); beep(1319, 100); delay(80); beep(1568, 180); }
void playScaredSound()   { beep(4000, 40); delay(30); beep(3000, 40); delay(30); beep(4000, 40); }

void updatePinkLedAutoOff() {
  if (pinkLedAutoOff && millis() >= lastPinkLedOff) {
    pinkLedState = false;
    pinkLedAutoOff = false;
    applyLeds();
  }
}

// ================================================================
//  Idle vocalisations (autonomous buzzer use)
// ================================================================
void updateIdleVocalisations() {
  if (screensaverActive) return;
  if (soul.isSleeping || (millis() - soul.lastIdleSound < soul.nextIdleSoundDelay)) return;
  if (buzzerOn) return;
  soul.lastIdleSound = millis();
  switch (soul.currentMood) {
    case Personality::MOOD_HAPPY:
    case Personality::MOOD_EUPHORIC:
    case Personality::MOOD_CONTENT:
      soul.nextIdleSoundDelay = random(12000, 20000);
      beep(random(2000, 3000), 50);
      break;
    case Personality::MOOD_BORED:
    case Personality::MOOD_LONELY:
      soul.nextIdleSoundDelay = random(15000, 25000);
      beep(500, 250);
      break;
    case Personality::MOOD_CURIOUS:
    case Personality::MOOD_PLAYFUL:
      soul.nextIdleSoundDelay = random(10000, 18000);
      beep(1800, 60);
      break;
    case Personality::MOOD_ANGRY:
    case Personality::MOOD_JEALOUS:
      soul.nextIdleSoundDelay = random(8000, 15000);
      beep(300, 100);
      break;
    case Personality::MOOD_SAD:
      soul.nextIdleSoundDelay = random(18000, 30000);
      beep(350, 300);
      break;
    default:
      soul.nextIdleSoundDelay = random(20000, 35000);
      break;
  }
}

// ================================================================
//  Learner-driven auto action selection
// ================================================================
void maybeRunLearnerAction() {
  if (screensaverActive || isUserDriving || soul.isSleeping || d4WiggleActive) return;
  if (soul.currentAutoAction != Personality::AUTO_NONE) return;
  if (millis() < soul.nextAutoAction) return;

  float feats[LEARNER_INPUT_DIM];
  float intensity = memory.recentTouchIntensity();
  bool moving = (motorAState != STOPPED || motorBState != STOPPED);
  learner.buildFeatures(feats, intensity, millis() - soul.lastInteractionTime, moving, memory.recentDualTouchRate(), memory.recentLongPetRate());
  int preferred = learner.infer(feats);

  // Long-term trait influence
  if (memory.traits.annoyedByDualTouch && soul.anger > 0.3f) {
    preferred = 5; // retreat bias
  }
  if (memory.traits.prefersPetting && soul.affection > 0.6f) {
    if (preferred == 5) preferred = 2; // prefer nudge over retreat
  }

  startAutoActionFromBias(preferred);

  float chance = soul.boredom * 0.4f + soul.curiosity * 0.3f + soul.energy * 0.3f;
  int iv = max(2000, (int)(5000 - chance * 3000));
  soul.nextAutoAction = millis() + random(iv, iv + 5000);
}

// ================================================================
//  SETUP
// ================================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n======== ESP32 Robot Awakening ========");

  // Load buzzer preference
  Preferences prefs;
  prefs.begin("noby", false);
  buzzerEnabled = prefs.getBool("buzzerOn", true);
  prefs.end();
  Serial.printf("[SOUL] Buzzer %s\n", buzzerEnabled ? "ENABLED" : "DISABLED");

  pinMode(STATUS_LED_PIN, OUTPUT);
  pinMode(PINK_LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  applyLeds();

  motorsBegin();
  touchBegin();
  faceBegin();

  // Soul + memory + learner
  soul.birthTime = millis();
  soul.lastInteractionTime = millis();
  soul.lastIdleSound = millis();
  soul.nextAutoAction = millis() + 10000;
  soul.nextEyeWander  = millis() + 2000;

  memory.begin();
  learner.loadFromNVS();   // falls back to initDefaults() if empty

  // Apply long-term trait influence to starting mood baseline
  if (memory.traits.avgHappiness > 0.6f) soul.happiness = 0.55f;
  if (memory.traits.annoyedByDualTouch) soul.fear = 0.15f;

  calibrateTouch();

  setFace(FACE_AWAKE, 2000);
  playWakeUpSound();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("AP: %s  IP: %s\n", WIFI_SSID, WiFi.softAPIP().toString().c_str());

  setupWebRoutes(server);
  server.begin();

  lastMemorySave = millis();
  Serial.println("[SOUL] I'm alive and learning! :)");
}

// ================================================================
//  LOOP
// ================================================================
void loop() {
  server.handleClient();
  scanTouches();

  // Screensaver
  if (!screensaverActive && !soul.isSleeping &&
      (millis() - soul.lastInteractionTime > SCREENSAVER_TIMEOUT_MS)) {
    screensaverActive = true;
    display.ssd1306_command(SSD1306_DISPLAYOFF);
    stopMotors();
    d4WiggleActive = false;
    d4CalmMode = false;
    Serial.println("[SOUL] Screensaver active — going dormant");
  }

  unsigned long now = millis();

  // Consciousness + idle sounds
  if (now - lastConsciousnessTick > 50) {
    lastConsciousnessTick = now;
    // Energy drain from motors
    if (!soul.isSleeping && (motorAState != STOPPED || motorBState != STOPPED)) {
      soul.energy -= 0.0002f;
    }
    soul.update(now);

    // Eye wander (respect force-look)
    if (now >= soul.nextEyeWander && now >= eyeForceLookUntil) {
      soul.eyeTargetX = (float)random(-100, 100) / 100.0f;
      soul.eyeTargetY = (float)random(-100, 100) / 100.0f;
      soul.nextEyeWander = now + random(1500, 5000);
    }
    soul.eyeLookX += (soul.eyeTargetX - soul.eyeLookX) * 0.05f;
    soul.eyeLookY += (soul.eyeTargetY - soul.eyeLookY) * 0.05f;

    // Sleep face/sound side-effects
    static bool wasSleeping = false;
    if (soul.isSleeping && !wasSleeping) {
      setFace(FACE_SLEEPY, 60000);
      stopMotors();
      playSleepySound();
      Serial.println("[SOUL] Falling asleep… zzz");
    }
    if (!soul.isSleeping && wasSleeping) {
      setFace(FACE_AWAKE, 2000);
      playWakeUpSound();
      Serial.println("[SOUL] Waking up!");
    }
    if (soul.isStartled && now < soul.startledUntil) {
      setFace(FACE_SURPRISED, 1500);
      playSurprisedSound();
    }
    wasSleeping = soul.isSleeping;

    updateIdleVocalisations();
    maybeRunLearnerAction();
  }

  // Periodic text messages on OLED
  if (now - lastTextCheck > 20000) {
    lastTextCheck = now;
    maybeShowTextMessage();
  }

  // Persist learner + traits
  if (now - lastMemorySave > MEMORY_SAVE_INTERVAL_MS) {
    lastMemorySave = now;
    learner.saveToNVS();
    memory.saveTraits();
  }

  updateD4Wiggle();
  updateFace();
  updateBuzzer();
  updatePinkLedAutoOff();
  updateAutoMovement();   // still runs for ongoing actions
}
