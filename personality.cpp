#include "personality.h"
#include "motors.h"   // for stopMotors, motor states
#include "face.h"     // for setFace, FaceEmotion
#include "config.h"
#include <Arduino.h>

Personality soul;

float clampF(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

int clampI(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

Personality::Personality() {
  happiness  = 0.5f;  anger     = 0.0f;  fear       = 0.1f;
  curiosity  = 0.6f;  energy    = 0.85f; loneliness = 0.0f;
  boredom    = 0.0f;  affection = 0.3f;
  currentMood = MOOD_CURIOUS;
  lastInteractionTime = 0; birthTime = 0;
  totalInteractions   = 0; lastPettingSession = 0;
  wasPetRecently      = false;
  isSleeping = false; isDreaming = false; isStartled = false;
  startledUntil = 0; dreamUntil = 0; lastMoodChange = 0;
  breathPhase = 0;
  eyeLookX = 0; eyeLookY = 0; eyeTargetX = 0; eyeTargetY = 0;
  nextEyeWander = 0;
  nextAutoAction = 0; currentAutoAction = AUTO_NONE; autoActionUntil = 0;
  lastIdleSound = 0; nextIdleSoundDelay = 12000;
  greetingDone = false;
}

String Personality::moodToString() const {
  switch (currentMood) {
    case MOOD_EUPHORIC:  return "EUPHORIC";
    case MOOD_HAPPY:     return "HAPPY";
    case MOOD_PLAYFUL:   return "PLAYFUL";
    case MOOD_CURIOUS:   return "CURIOUS";
    case MOOD_CALM:      return "CALM";
    case MOOD_BORED:     return "BORED";
    case MOOD_LONELY:    return "LONELY";
    case MOOD_ANXIOUS:   return "ANXIOUS";
    case MOOD_ANGRY:     return "ANGRY";
    case MOOD_SCARED:    return "SCARED";
    case MOOD_SAD:       return "SAD";
    case MOOD_SLEEPY:    return "SLEEPY";
    case MOOD_DREAMING:  return "DREAMING";
    case MOOD_SURPRISED: return "SURPRISED";
    case MOOD_CONTENT:   return "CONTENT";
    case MOOD_JEALOUS:   return "JEALOUS";
    default:             return "UNKNOWN";
  }
}

// ================================================================
//  Consciousness engine — emotional decay, sleep, mood selection
// ================================================================
void Personality::update(unsigned long now) {
  unsigned long since = now - lastInteractionTime;

  // — emotional decay —
  float dt = 0.001f;
  happiness  += (0.4f - happiness) * dt;
  anger      *= (1.0f - dt * 2.0f);  if (anger  < 0.01f) anger  = 0;
  fear       *= (1.0f - dt * 1.5f);  if (fear   < 0.01f) fear   = 0;
  curiosity  += (0.5f - curiosity) * dt * 0.5f + (float)random(-10, 10) / 1000.0f;
  curiosity   = clampF(curiosity, 0, 1);

  if (isSleeping) {
    energy += 0.002f;
  } else {
    energy -= 0.00005f;
    // external motor activity check is done by caller if needed
  }
  energy = clampF(energy, 0, 1);

  // — social needs —
  if (since > 10000) boredom += 0.001f;  else boredom *= 0.95f;
  boredom   = clampF(boredom, 0, 1);
  if (since > 30000) loneliness += 0.0005f; else if (since < 5000) loneliness *= 0.98f;
  loneliness = clampF(loneliness, 0, 1);
  if (wasPetRecently) affection += 0.005f; else affection += (0.2f - affection) * 0.001f;
  affection  = clampF(affection, 0, 1);

  // — sleep system —
  if (energy < 0.15f && !isSleeping) {
    isSleeping = true;
    isDreaming = false;
    // face + sound handled by caller / face module
  }
  if (isSleeping) {
    if (!isDreaming && energy > 0.3f && random(5000) < 10) {
      isDreaming = true;
      dreamUntil = now + random(3000, 8000);
    }
    if (isDreaming && now >= dreamUntil) {
      isDreaming = false;
    }
    if (energy > 0.7f) {
      isSleeping = isDreaming = false;
      happiness += 0.2f;
    }
    if (since < 2000 && energy > 0.3f) {
      isSleeping = isDreaming = false;
      isStartled = true;
      startledUntil = now + 1000;
    }
  }

  // — breathing & eyes —
  breathPhase += 0.02f;
  // eye wander is driven externally when force-look is not active

  // — pet-recently flag fades —
  if (since > 5000) wasPetRecently = false;

  // — mood determination —
  Mood m = currentMood;
  if      (isSleeping)                       m = isDreaming ? MOOD_DREAMING : MOOD_SLEEPY;
  else if (isStartled && now < startledUntil) m = MOOD_SURPRISED;
  else if (happiness > 0.85f)                m = MOOD_EUPHORIC;
  else if (anger      > 0.6f)                m = MOOD_ANGRY;
  else if (fear       > 0.5f)                m = MOOD_SCARED;
  else if (happiness  > 0.65f)               m = MOOD_HAPPY;
  else if (curiosity  > 0.7f && energy > 0.4f) m = MOOD_PLAYFUL;
  else if (curiosity  > 0.5f)                m = MOOD_CURIOUS;
  else if (loneliness > 0.6f)                m = MOOD_LONELY;
  else if (boredom    > 0.6f)                m = MOOD_BORED;
  else if (energy     < 0.3f)                m = MOOD_SLEEPY;
  else if (happiness  < 0.3f)                m = MOOD_SAD;
  else if (affection  > 0.7f && happiness > 0.5f) m = MOOD_CONTENT;
  else                                        m = MOOD_CALM;

  if (m != currentMood) {
    currentMood = m;
    lastMoodChange = now;
    Serial.printf("[SOUL] Mood → %s\n", moodToString().c_str());
  }
}
