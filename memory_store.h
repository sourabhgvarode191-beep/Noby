#pragma once

#include "config.h"
#include <Arduino.h>

// ================================================================
//  Two-tier memory
//
//  RAM  — fixed-size ring buffer of recent interaction events
//  NVS  — long-term traits + learner weights (handled by Learner)
// ================================================================

struct Event {
  uint32_t timestamp;     // millis()
  uint8_t  touchMask;     // bit 0..3 = which plates were active
  uint8_t  mood;          // Personality::Mood at the time
  int8_t   action;        // learner action index or -1
  int8_t   rewardQ;       // reward * 100, stored as int8
};

struct LongTermTraits {
  float avgHappiness;
  float avgAnger;
  float avgAffection;
  uint32_t lifetimeInteractions;
  uint8_t  annoyedByDualTouch;   // 0/1 flag learned over time
  uint8_t  prefersPetting;       // 0/1
  uint16_t version;              // for future schema changes
};

class MemoryStore {
public:
  Event ring[EVENT_LOG_SIZE];
  size_t head;
  size_t count;

  LongTermTraits traits;

  void begin();
  void pushEvent(const Event& e);
  float recentTouchIntensity(unsigned long windowMs = 300000) const;
  float recentDualTouchRate(unsigned long windowMs = 120000) const;
  float recentLongPetRate(unsigned long windowMs = 120000) const;
  void updateTraitsFromEvent(const Event& e);
  void saveTraits();
  void loadTraits();
  void resetAll();
};

extern MemoryStore memory;
