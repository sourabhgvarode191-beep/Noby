#pragma once

#include "config.h"
#include <Arduino.h>

// ================================================================
//  Personality — the emotional core ("soul")
// ================================================================

struct Personality {
  // Core emotional dimensions (0.0 – 1.0)
  float happiness;
  float anger;
  float fear;
  float curiosity;
  float energy;
  float loneliness;
  float boredom;
  float affection;

  // Derived mood
  enum Mood {
    MOOD_EUPHORIC, MOOD_HAPPY, MOOD_PLAYFUL, MOOD_CURIOUS,
    MOOD_CALM, MOOD_BORED, MOOD_LONELY, MOOD_ANXIOUS,
    MOOD_ANGRY, MOOD_SCARED, MOOD_SAD, MOOD_SLEEPY,
    MOOD_DREAMING, MOOD_SURPRISED,
    // New moods driven by learner / long-term traits
    MOOD_CONTENT,   // settled, mildly positive after consistent good interactions
    MOOD_JEALOUS    // negative reaction when attention patterns change abruptly
  };
  Mood currentMood;

  // Memory / lifetime stats
  unsigned long lastInteractionTime;
  unsigned long birthTime;
  uint32_t totalInteractions;
  uint32_t lastPettingSession;
  bool wasPetRecently;

  // State flags
  bool isSleeping;
  bool isDreaming;
  bool isStartled;
  unsigned long startledUntil;
  unsigned long dreamUntil;
  unsigned long lastMoodChange;

  // Breathing & eyes
  float breathPhase;
  float eyeLookX, eyeLookY;
  float eyeTargetX, eyeTargetY;
  unsigned long nextEyeWander;

  // Autonomous behaviour
  unsigned long nextAutoAction;
  enum AutoAction {
    AUTO_NONE, AUTO_WANDER, AUTO_SPIN, AUTO_NUDGE,
    AUTO_DANCE, AUTO_EXPLORE, RETREAT, AUTO_PACE
  };
  AutoAction currentAutoAction;
  unsigned long autoActionUntil;

  // Idle vocalisation
  unsigned long lastIdleSound;
  unsigned long nextIdleSoundDelay;

  // Startup greeting done?
  bool greetingDone;

  Personality();

  void update(unsigned long now);          // consciousness tick
  String moodToString() const;
};

// Global soul instance (defined in personality.cpp)
extern Personality soul;

// Helpers
float clampF(float v, float lo, float hi);
int   clampI(int v, int lo, int hi);
