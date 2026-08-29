#pragma once

#include "config.h"
#include <Arduino.h>

// ================================================================
//  Onboard Adaptive Learning System  (v2 — larger net + richer features)
//
//  Architecture: 16 → 16 → 6  fully-connected, int8 weights
//
//  INPUT FEATURES (all roughly in [-1, +1]):
//    [0]  happiness
//    [1]  anger
//    [2]  fear
//    [3]  curiosity
//    [4]  energy
//    [5]  loneliness
//    [6]  boredom
//    [7]  affection
//    [8]  recent touch intensity (last ~5 min)
//    [9]  time-since-last-interaction (sat at 2 min)
//    [10] motor activity (moving / still)
//    [11] uptime fraction of day
//    [12] dual-touch happened recently (threat signal)
//    [13] long-petting happened recently (affection signal)
//    [14] long-term "prefers petting" trait
//    [15] long-term "annoyed by dual-touch" trait
//
//  OUTPUTS (action biases):
//    0=wander  1=spin  2=nudge  3=dance  4=explore  5=retreat
//
//  Training: online delta-rule + light Hebbian after each reward.
//  Persistence: full int8 weight blob + trainSteps in NVS.
// ================================================================

struct Learner {
  int8_t w1[LEARNER_HIDDEN_DIM][LEARNER_INPUT_DIM];
  int8_t b1[LEARNER_HIDDEN_DIM];
  int8_t w2[LEARNER_OUTPUT_DIM][LEARNER_HIDDEN_DIM];
  int8_t b2[LEARNER_OUTPUT_DIM];

  uint32_t trainSteps;
  int8_t   lastPreferred;

  void initDefaults();
  void loadFromNVS();
  void saveToNVS();

  int  infer(const float features[LEARNER_INPUT_DIM]);
  void train(const float features[LEARNER_INPUT_DIM], int action, float reward);

  // Richer feature builder (pulls from soul + memory traits + recent events)
  void buildFeatures(float out[LEARNER_INPUT_DIM],
                     float recentTouchIntensity,
                     unsigned long msSinceInteraction,
                     bool motorsMoving,
                     float dualTouchRecent,   // 0..1
                     float longPetRecent);    // 0..1
};

extern Learner learner;
