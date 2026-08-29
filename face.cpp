#include "face.h"
#include "personality.h"
#include "config.h"
#include <Wire.h>

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

FaceEmotion faceEmotion      = FACE_NEUTRAL;
FaceEmotion baseEmotion      = FACE_NEUTRAL;
unsigned long emotionUntil   = 0;
unsigned long blinkUntil     = 0;
unsigned long lastAutoBlinkAt = 0;
unsigned long autoBlinkUntil = 0;
unsigned long lastEyeAnimFrame = 0;
uint8_t eyeAnimFrame         = 0;
bool screensaverActive       = false;

// Text overlay state
static const char* pendingText = nullptr;
static unsigned long textUntil = 0;
static unsigned long lastTextShown = 0;

// Force-look (used by touch)
extern unsigned long eyeForceLookUntil;

void faceBegin() {
  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("ERROR: SSD1306!");
  } else {
    Serial.println("OLED OK");
  }
}

void wakeScreensaver() {
  if (screensaverActive) {
    screensaverActive = false;
    display.ssd1306_command(SSD1306_DISPLAYON);
  }
}

String emotionToString(FaceEmotion e) {
  switch (e) {
    case FACE_HAPPY:      return "HAPPY";
    case FACE_ANGRY:      return "ANGRY";
    case FACE_SAD:        return "SAD";
    case FACE_SURPRISED:  return "SURPRISED";
    case FACE_BLINK:      return "BLINK";
    case FACE_LOVE:       return "LOVE";
    case FACE_WINK:       return "WINK";
    case FACE_SLEEPY:     return "SLEEPY";
    case FACE_COOL:       return "COOL";
    case FACE_CUTE:       return "CUTE";
    case FACE_SCARED:     return "SCARED";
    case FACE_DREAMING:   return "DREAMING";
    case FACE_DEAD:       return "DEAD";
    case FACE_SUSPICIOUS: return "SUSPICIOUS";
    case FACE_EXCITED:    return "EXCITED";
    case FACE_POUT:       return "POUT";
    case FACE_AWAKE:      return "AWAKE";
    default:              return "NEUTRAL";
  }
}

void setFace(FaceEmotion e, unsigned int ms) {
  baseEmotion = e;
  faceEmotion = e;
  emotionUntil = millis() + ms;
  blinkUntil = 0;
  eyeAnimFrame = 0;
  lastEyeAnimFrame = millis();
}

void triggerBlink(unsigned int ms) {
  faceEmotion = FACE_BLINK;
  blinkUntil = millis() + ms;
}

// ---- helpers: bigger pupils + soft wobble for cute/pet feel ----
static int pupilOX() { return (int)(soul.eyeLookX * 5); }
static int pupilOY() { return (int)(soul.eyeLookY * 4); }

// soft vertical bounce (breath + tiny jitter)
static int wobbleY() {
  return (int)(sin(soul.breathPhase) * 2.0f + sin(millis() * 0.008f) * 1.2f);
}
// horizontal micro-sway
static int wobbleX() {
  return (int)(sin(millis() * 0.005f) * 1.5f);
}

// draw a big shiny pupil inside a white eye
static void shinyPupil(int cx, int cy, int r) {
  display.fillCircle(cx, cy, r, BLACK);
  // big highlight
  display.fillCircle(cx - r / 3, cy - r / 3, max(2, r / 3), WHITE);
  // tiny secondary sparkle
  if (r >= 6) display.fillCircle(cx + r / 4, cy + r / 5, 1, WHITE);
}

// ---- drawing primitives — larger, thicker, more expressive ----

static void drawBlinkEyes() {
  display.clearDisplay();
  int wy = 28 + wobbleY() / 2;
  // thick closed lids
  display.fillRoundRect(12, wy, 44, 6, 3, WHITE);
  display.fillRoundRect(72, wy, 44, 6, 3, WHITE);
  // cute little lashes
  display.drawLine(14, wy, 12, wy - 4, WHITE);
  display.drawLine(20, wy, 18, wy - 5, WHITE);
  display.drawLine(100, wy, 102, wy - 4, WHITE);
  display.drawLine(106, wy, 108, wy - 5, WHITE);
  display.display();
}

static void drawNeutralEyes() {
  display.clearDisplay();
  float b = sin(soul.breathPhase) * 2.0f;
  int eH = 32 + (int)b;
  int eY = 14 - (int)(b / 2) + wobbleY();
  int wx = wobbleX();

  // big soft eyes
  display.fillRoundRect(10 + wx, eY, 46, eH, 14, WHITE);
  display.fillRoundRect(72 + wx, eY, 46, eH, 14, WHITE);

  shinyPupil(33 + wx + pupilOX(), 30 + pupilOY() + wobbleY() / 2, 8);
  shinyPupil(95 + wx + pupilOX(), 30 + pupilOY() + wobbleY() / 2, 8);

  display.display();
}

static void drawHappyEyes() {
  display.clearDisplay();
  int bn = (int)(sin(soul.breathPhase * 2.2f) * 4.0f);
  int wy = wobbleY();
  int wx = wobbleX();

  // thick upward arcs (happy closed eyes)
  for (int t = 0; t < 4; t++) {
    for (int i = 0; i < 28; i++) {
      float a = (float)i / 27.0f * PI;
      int x1 = 14 + wx + i;
      int y1 = 36 + wy - (int)(sin(a) * (14 + bn)) + t;
      display.drawPixel(x1, y1, WHITE);
      int x2 = 86 + wx + i;
      int y2 = 36 + wy - (int)(sin(a) * (14 + bn)) + t;
      display.drawPixel(x2, y2, WHITE);
    }
  }

  // rosy cheeks
  display.fillCircle(18 + wx, 46 + wy, 5, WHITE);
  display.fillCircle(110 + wx, 46 + wy, 5, WHITE);

  display.display();
}

static void drawAngryEyes() {
  display.clearDisplay();
  int tw = (sin(millis() * 0.012f) > 0.7f) ? 2 : 0;  // tremble
  int wy = wobbleY() / 2;
  int wx = wobbleX() / 2;

  // slanted angry eyes
  display.fillRoundRect(10 + wx, 16 + tw + wy, 46, 26, 10, WHITE);
  display.fillTriangle(10 + wx, 16 + tw + wy, 56 + wx, 8 + tw + wy, 56 + wx, 24 + tw + wy, WHITE);

  display.fillRoundRect(72 + wx, 16 + tw + wy, 46, 26, 10, WHITE);
  display.fillTriangle(118 + wx, 16 + tw + wy, 72 + wx, 8 + tw + wy, 72 + wx, 24 + tw + wy, WHITE);

  shinyPupil(33 + wx, 30 + tw + wy, 7);
  shinyPupil(95 + wx, 30 + tw + wy, 7);

  // angry mouth line
  display.fillRoundRect(48, 52 + wy, 32, 4, 2, WHITE);
  display.drawLine(48, 54 + wy, 40, 58 + wy, WHITE);
  display.drawLine(80, 54 + wy, 88, 58 + wy, WHITE);

  display.display();
}

static void drawSadEyes() {
  display.clearDisplay();
  int dr = (int)(sin(soul.breathPhase * 0.6f) * 2.0f);
  int wy = wobbleY();
  int wx = wobbleX() / 2;

  // droopy eyes
  display.fillRoundRect(10 + wx, 14 + wy, 46, 28, 12, WHITE);
  display.fillTriangle(10 + wx, 42 + wy, 56 + wx, 42 + wy, 33 + wx, 34 + dr + wy, WHITE);

  display.fillRoundRect(72 + wx, 14 + wy, 46, 28, 12, WHITE);
  display.fillTriangle(72 + wx, 42 + wy, 118 + wx, 42 + wy, 95 + wx, 34 + dr + wy, WHITE);

  shinyPupil(33 + wx, 26 + wy, 7);
  shinyPupil(95 + wx, 26 + wy, 7);

  // single tear
  int tearY = 48 + (int)(sin(millis() * 0.004f) * 3);
  display.fillCircle(40 + wx, tearY, 2, WHITE);
  display.fillCircle(40 + wx, tearY + 4, 1, WHITE);

  display.display();
}

static void drawSurprisedEyes() {
  display.clearDisplay();
  int p = (int)(sin(millis() * 0.006f) * 3.0f);
  int wy = wobbleY();
  int wx = wobbleX();

  // huge round eyes
  display.drawCircle(33 + wx, 30 + wy, 18 + p, WHITE);
  display.drawCircle(33 + wx, 30 + wy, 17 + p, WHITE);
  display.fillCircle(33 + wx, 30 + wy, 10, WHITE);
  shinyPupil(33 + wx, 30 + wy, 5);

  display.drawCircle(95 + wx, 30 + wy, 18 + p, WHITE);
  display.drawCircle(95 + wx, 30 + wy, 17 + p, WHITE);
  display.fillCircle(95 + wx, 30 + wy, 10, WHITE);
  shinyPupil(95 + wx, 30 + wy, 5);

  // open mouth
  display.fillCircle(64, 54 + wy, 6, WHITE);
  display.fillCircle(64, 54 + wy, 3, BLACK);

  display.display();
}

static void drawLoveEyes() {
  display.clearDisplay();
  int p = (int)(sin(millis() * 0.004f) * 2.5f);
  int wy = wobbleY();
  int wx = wobbleX();

  // big beating hearts
  auto heart = [&](int cx, int cy) {
    display.fillCircle(cx - 7, cy - 2, 8 + p, WHITE);
    display.fillCircle(cx + 7, cy - 2, 8 + p, WHITE);
    display.fillTriangle(cx - 14, cy + 2, cx + 14, cy + 2, cx, cy + 18 + p, WHITE);
  };
  heart(33 + wx, 26 + wy);
  heart(95 + wx, 26 + wy);

  display.display();
}

static void drawSleepyEyes() {
  display.clearDisplay();
  int cl = (int)(sin(soul.breathPhase * 0.35f) * 4.0f);
  int eH = max(5, 16 + cl);
  int wy = wobbleY() / 2;
  int wx = wobbleX() / 2;

  display.fillRoundRect(12 + wx, 22 + wy, 44, eH, 8, WHITE);
  display.fillRoundRect(72 + wx, 22 + wy, 44, eH, 8, WHITE);

  if (eH > 10) {
    display.fillCircle(34 + wx, 30 + wy, 5, BLACK);
    display.fillCircle(94 + wx, 30 + wy, 5, BLACK);
  }

  // floating Zzz
  int zy = 8 + (int)(sin(millis() * 0.003f) * 6.0f);
  display.setTextSize(2);
  display.setTextColor(WHITE);
  display.setCursor(100, zy);
  display.print("z");
  display.setTextSize(1);
  display.setCursor(112, zy - 8);
  display.print("z");
  display.setCursor(118, zy - 14);
  display.print("z");

  display.display();
}

static void drawCuteEyes() {
  display.clearDisplay();
  int w = (int)(sin(millis() * 0.005f) * 2.0f);
  int wy = wobbleY();
  int wx = wobbleX();

  // big round sparkly eyes
  display.fillCircle(33 + wx, 28 + wy, 16, WHITE);
  display.fillCircle(95 + wx, 28 + wy, 16, WHITE);

  shinyPupil(33 + wx + w, 30 + wy, 9);
  shinyPupil(95 + wx + w, 30 + wy, 9);

  // blush
  display.fillCircle(16 + wx, 48 + wy, 4, WHITE);
  display.fillCircle(112 + wx, 48 + wy, 4, WHITE);

  // tiny smile
  for (int i = 0; i < 16; i++) {
    float a = (float)i / 15.0f * PI;
    int x = 56 + i;
    int y = 52 + wy - (int)(sin(a) * 5);
    display.drawPixel(x, y, WHITE);
    display.drawPixel(x, y + 1, WHITE);
  }

  display.display();
}

static void drawScaredEyes() {
  display.clearDisplay();
  int tr = (int)(sin(millis() * 0.025f) * 3.0f);  // shake
  int wy = wobbleY() / 2;

  // wide terrified eyes
  display.fillCircle(33 + tr, 28 + wy, 18, WHITE);
  display.fillCircle(95 + tr, 28 + wy, 18, WHITE);
  shinyPupil(33 + tr, 28 + wy, 5);
  shinyPupil(95 + tr, 28 + wy, 5);

  // sweat drop
  display.fillCircle(60, 12 + (tr > 0 ? 2 : 0), 3, WHITE);
  display.fillTriangle(57, 14, 63, 14, 60, 22, WHITE);

  display.display();
}

static void drawDreamingEyes() {
  display.clearDisplay();
  int wy = wobbleY() / 2;
  // closed soft lids
  display.fillRoundRect(12, 28 + wy, 44, 5, 2, WHITE);
  display.fillRoundRect(72, 28 + wy, 44, 5, 2, WHITE);

  // floating dream bubbles
  int bb = (int)(sin(millis() * 0.003f) * 6.0f);
  display.drawCircle(105, 14 + bb, 6, WHITE);
  display.drawCircle(105, 14 + bb, 5, WHITE);
  display.drawCircle(114, 6 + bb / 2, 3, WHITE);
  display.fillCircle(108, 12 + bb, 1, WHITE);  // star inside

  display.display();
}

static void drawExcitedEyes() {
  display.clearDisplay();
  int bn = (int)(sin(millis() * 0.014f) * 4.0f);
  int wy = wobbleY();
  int wx = wobbleX();

  // bouncing big eyes
  display.fillCircle(33 + wx, 28 + bn + wy, 16, WHITE);
  display.fillCircle(95 + wx, 28 + bn + wy, 16, WHITE);
  shinyPupil(33 + wx, 28 + bn + wy, 8);
  shinyPupil(95 + wx, 28 + bn + wy, 8);

  // star sparkles
  auto star = [&](int x, int y) {
    display.drawLine(x - 3, y, x + 3, y, WHITE);
    display.drawLine(x, y - 3, x, y + 3, WHITE);
    display.drawLine(x - 2, y - 2, x + 2, y + 2, WHITE);
    display.drawLine(x - 2, y + 2, x + 2, y - 2, WHITE);
  };
  if ((millis() / 200) % 2 == 0) {
    star(18 + wx, 12 + wy);
    star(110 + wx, 14 + wy);
  }

  display.display();
}

static void drawCoolEyes() {
  display.clearDisplay();
  int wy = wobbleY() / 2;
  int wx = wobbleX() / 2;

  // thick cool shades
  display.fillRoundRect(8 + wx, 18 + wy, 52, 26, 8, WHITE);
  display.fillRoundRect(68 + wx, 18 + wy, 52, 26, 8, WHITE);
  display.fillRect(56 + wx, 28 + wy, 16, 5, WHITE);  // bridge

  // cool reflection lines
  display.drawLine(16 + wx, 24 + wy, 28 + wx, 36 + wy, BLACK);
  display.drawLine(22 + wx, 22 + wy, 34 + wx, 34 + wy, BLACK);
  display.drawLine(80 + wx, 24 + wy, 92 + wx, 36 + wy, BLACK);
  display.drawLine(86 + wx, 22 + wy, 98 + wx, 34 + wy, BLACK);

  display.display();
}

static void drawWinkEyes() {
  display.clearDisplay();
  int wy = wobbleY();
  int wx = wobbleX();

  // left eye open & cute
  display.fillCircle(33 + wx, 28 + wy, 15, WHITE);
  shinyPupil(33 + wx, 30 + wy, 8);

  // right eye winked (happy arc)
  for (int t = 0; t < 3; t++) {
    for (int i = 0; i < 24; i++) {
      float a = (float)i / 23.0f * PI;
      int x = 84 + wx + i;
      int y = 34 + wy - (int)(sin(a) * 12) + t;
      display.drawPixel(x, y, WHITE);
    }
  }

  // little heart near wink
  display.fillCircle(110, 18, 3, WHITE);
  display.fillCircle(116, 18, 3, WHITE);
  display.fillTriangle(107, 20, 119, 20, 113, 28, WHITE);

  display.display();
}

static void drawSuspiciousEyes() {
  display.clearDisplay();
  int wy = wobbleY() / 2;
  int wx = wobbleX() / 2;

  // narrowed eyes with raised brow feel
  display.fillRoundRect(12 + wx, 22 + wy, 44, 18, 8, WHITE);
  display.fillRoundRect(72 + wx, 22 + wy, 44, 18, 8, WHITE);

  // pupils shifted sideways (side-eye)
  shinyPupil(40 + wx, 31 + wy, 6);
  shinyPupil(102 + wx, 31 + wy, 6);

  // suspicious brow lines
  display.drawLine(14 + wx, 16 + wy, 50 + wx, 20 + wy, WHITE);
  display.drawLine(14 + wx, 17 + wy, 50 + wx, 21 + wy, WHITE);
  display.drawLine(78 + wx, 20 + wy, 114 + wx, 16 + wy, WHITE);
  display.drawLine(78 + wx, 21 + wy, 114 + wx, 17 + wy, WHITE);

  display.display();
}

static void drawPoutEyes() {
  display.clearDisplay();
  int wy = wobbleY();
  int wx = wobbleX() / 2;

  // slightly narrowed, looking away
  display.fillRoundRect(12 + wx, 18 + wy, 44, 24, 10, WHITE);
  display.fillRoundRect(72 + wx, 18 + wy, 44, 24, 10, WHITE);

  shinyPupil(28 + wx, 30 + wy, 7);   // looking left
  shinyPupil(88 + wx, 30 + wy, 7);

  // pouty mouth
  display.fillCircle(64, 52 + wy, 8, WHITE);
  display.fillCircle(64, 48 + wy, 8, BLACK);  // cut top → pout

  display.display();
}

static void drawAwakeEyes() {
  display.clearDisplay();
  int p = (int)(sin(millis() * 0.01f) * 2.0f);
  int wy = wobbleY();
  int wx = wobbleX();

  // wide awake, bright
  display.fillCircle(33 + wx, 28 + wy, 16 + p, WHITE);
  display.fillCircle(95 + wx, 28 + wy, 16 + p, WHITE);
  shinyPupil(33 + wx, 28 + wy, 7);
  shinyPupil(95 + wx, 28 + wy, 7);

  // alert eyebrows
  display.fillRoundRect(14 + wx, 8 + wy, 30, 4, 2, WHITE);
  display.fillRoundRect(84 + wx, 8 + wy, 30, 4, 2, WHITE);

  display.display();
}

static void drawDeadEyes() {
  display.clearDisplay();
  int wy = wobbleY() / 3;

  // X X eyes
  auto cross = [&](int cx, int cy) {
    display.drawLine(cx - 10, cy - 10, cx + 10, cy + 10, WHITE);
    display.drawLine(cx - 10, cy - 9, cx + 10, cy + 11, WHITE);
    display.drawLine(cx + 10, cy - 10, cx - 10, cy + 10, WHITE);
    display.drawLine(cx + 10, cy - 9, cx - 10, cy + 11, WHITE);
  };
  cross(33, 28 + wy);
  cross(95, 28 + wy);

  // flat mouth
  display.fillRect(48, 50 + wy, 32, 3, WHITE);

  display.display();
}

// ---- improved text overlay: larger, high-contrast, readable from ~50 cm ----
static void drawTextOverlay(const char* msg) {
  display.clearDisplay();
  display.setTextColor(WHITE);

  // Prefer size 2 for distance readability (12x16 px per char)
  display.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(msg, 0, 0, &x1, &y1, &w, &h);

  // If too wide for size 2, fall back to size 1
  if (w > SCREEN_WIDTH - 4) {
    display.setTextSize(1);
    display.getTextBounds(msg, 0, 0, &x1, &y1, &w, &h);
  }

  int x = (SCREEN_WIDTH - (int)w) / 2;
  if (x < 2) x = 2;
  int y = (SCREEN_HEIGHT - (int)h) / 2;

  // subtle bounce so text also feels alive
  y += (int)(sin(millis() * 0.006f) * 2.0f);

  display.setCursor(x, y);
  display.print(msg);
  display.display();
}

void forceTextMessage(const char* msg, unsigned long durationMs) {
  pendingText = msg;
  textUntil = millis() + durationMs;
  lastTextShown = millis();
}

void maybeShowTextMessage() {
  if (screensaverActive || soul.isSleeping) return;
  if (millis() - lastTextShown < FACE_TEXT_COOLDOWN_MS) return;

  const char* msg = nullptr;
  switch (soul.currentMood) {
    case Personality::MOOD_HAPPY:
    case Personality::MOOD_EUPHORIC:
      msg = (random(2) == 0) ? "Hi friend!" : "So happy!";
      break;
    case Personality::MOOD_CURIOUS:
      msg = (random(2) == 0) ? "What's that?" : "Tell me!";
      break;
    case Personality::MOOD_LONELY:
      msg = (random(2) == 0) ? "Miss you..." : "Come back?";
      break;
    case Personality::MOOD_ANGRY:
    case Personality::MOOD_JEALOUS:
      msg = (random(2) == 0) ? "Hey! Stop!" : "Not fair...";
      break;
    case Personality::MOOD_CONTENT:
      msg = (random(2) == 0) ? "I remember!" : "Nice day.";
      break;
    case Personality::MOOD_BORED:
      msg = (random(2) == 0) ? "Play with me?" : "Bored...";
      break;
    case Personality::MOOD_SAD:
      msg = (random(2) == 0) ? "Need a hug" : "Sad...";
      break;
    case Personality::MOOD_PLAYFUL:
      msg = (random(2) == 0) ? "Hehe!" : "Let's play!";
      break;
    case Personality::MOOD_SCARED:
      msg = "Yikes!";
      break;
    case Personality::MOOD_SURPRISED:
      msg = "Oh!";
      break;
    default:
      break;
  }
  if (msg) {
    forceTextMessage(msg, 2800);
  }
}

void updateFace() {
  if (screensaverActive) return;
  unsigned long now = millis();

  // Text overlay takes priority while active
  if (pendingText && now < textUntil) {
    drawTextOverlay(pendingText);
    return;
  }
  if (pendingText && now >= textUntil) {
    pendingText = nullptr;
  }

  if (soul.isSleeping) {
    if (soul.isDreaming) drawDreamingEyes();
    else drawSleepyEyes();
    return;
  }
  if (blinkUntil && now < blinkUntil) {
    drawBlinkEyes();
    return;
  }
  if (blinkUntil && now >= blinkUntil) blinkUntil = 0;

  if (now < emotionUntil) {
    switch (faceEmotion) {
      case FACE_HAPPY:      drawHappyEyes(); break;
      case FACE_ANGRY:      drawAngryEyes(); break;
      case FACE_SAD:        drawSadEyes(); break;
      case FACE_SURPRISED:  drawSurprisedEyes(); break;
      case FACE_LOVE:       drawLoveEyes(); break;
      case FACE_SLEEPY:     drawSleepyEyes(); break;
      case FACE_COOL:       drawCoolEyes(); break;
      case FACE_CUTE:       drawCuteEyes(); break;
      case FACE_SCARED:     drawScaredEyes(); break;
      case FACE_DREAMING:   drawDreamingEyes(); break;
      case FACE_EXCITED:    drawExcitedEyes(); break;
      case FACE_BLINK:      drawBlinkEyes(); break;
      case FACE_WINK:       drawWinkEyes(); break;
      case FACE_SUSPICIOUS: drawSuspiciousEyes(); break;
      case FACE_POUT:       drawPoutEyes(); break;
      case FACE_AWAKE:      drawAwakeEyes(); break;
      case FACE_DEAD:       drawDeadEyes(); break;
      default:              drawNeutralEyes(); break;
    }
    return;
  }

  faceEmotion = FACE_NEUTRAL;
  baseEmotion = FACE_NEUTRAL;

  // auto blink
  if (now - lastAutoBlinkAt > 3200 + random(0, 2200)) {
    lastAutoBlinkAt = now;
    autoBlinkUntil = now + 140;
  }
  if (now < autoBlinkUntil) {
    drawBlinkEyes();
    return;
  }

  // idle face follows mood — more expressive mapping
  switch (soul.currentMood) {
    case Personality::MOOD_EUPHORIC:
    case Personality::MOOD_HAPPY:    drawHappyEyes(); break;
    case Personality::MOOD_PLAYFUL:  drawCuteEyes(); break;
    case Personality::MOOD_CURIOUS:  drawNeutralEyes(); break;
    case Personality::MOOD_CONTENT:  drawHappyEyes(); break;
    case Personality::MOOD_BORED:    drawPoutEyes(); break;
    case Personality::MOOD_LONELY:   drawSadEyes(); break;
    case Personality::MOOD_ANGRY:
    case Personality::MOOD_JEALOUS:  drawAngryEyes(); break;
    case Personality::MOOD_SCARED:   drawScaredEyes(); break;
    case Personality::MOOD_SAD:      drawSadEyes(); break;
    case Personality::MOOD_SURPRISED: drawSurprisedEyes(); break;
    case Personality::MOOD_SLEEPY:   drawSleepyEyes(); break;
    case Personality::MOOD_DREAMING: drawDreamingEyes(); break;
    default:                         drawNeutralEyes(); break;
  }
}
