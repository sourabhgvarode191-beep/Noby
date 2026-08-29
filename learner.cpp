#include "learner.h"
#include "personality.h"
#include "memory_store.h"
#include <Preferences.h>
#include <math.h>
#include <string.h>

Learner learner;

static inline int8_t clampI8(int v) {
  if (v > 127) return 127;
  if (v < -128) return -128;
  return (int8_t)v;
}

static inline float dequant(int8_t w) {
  return (float)w / (float)WEIGHT_SCALE;
}

void Learner::initDefaults() {
  // Teacher weights derived from real robot export (65 train steps).
  // Biases: petting → nudge, dual-touch → retreat, happy → dance/wander.
  // Used when NVS is empty or after Reset Memory.
  static const int8_t tw1[LEARNER_HIDDEN_DIM][LEARNER_INPUT_DIM] = {
    {8, 1, -5, -11, 10, -5, -2, 13, 13, 0, 6, -2, 5, -10, 9, 9},
    {-5, 2, -4, 7, -12, -12, 10, -11, -5, -12, -12, -5, 6, -5, -12, -7},
    {-3, -1, 7, 4, 11, -6, -6, 6, -8, 2, -5, -6, -7, 4, 7, -5},
    {-3, 9, -11, 2, 6, -5, 2, -11, 8, 12, 3, 4, 2, -3, -2, -6},
    {2, 4, 0, 9, -4, -11, 2, 6, -11, 4, 4, 6, -6, 9, 9, -11},
    {-7, 2, 3, 11, 7, 2, -9, -2, -11, 12, -5, 0, -2, -12, 10, -8},
    {11, 9, -6, 4, 1, 3, 9, 11, -6, 11, 12, 11, 9, -9, 3, -12},
    {-6, 6, 2, 8, 4, -4, 2, -11, 4, 5, -4, 8, 7, 0, 5, -6},
    {4, -5, -6, 3, 2, 5, -9, -7, -9, -12, -3, 0, 3, 4, 6, -11},
    {-1, -10, 6, 6, -2, -2, -3, -7, 2, 1, 10, -10, -3, -2, 9, 7},
    {-3, 2, -12, -12, -11, -6, 4, -7, 6, 1, -11, 0, 10, 9, 9, -4},
    {-8, 3, 7, 6, 0, -11, 0, 7, 8, 6, -7, 7, -12, 10, 7, 1},
    {-11, -8, -2, -7, 5, 6, 0, 11, -1, 8, 12, 9, -2, -8, -5, -12},
    {5, -8, -12, -3, -8, -1, -7, -8, -5, -4, -4, 3, 1, -2, -8, -9},
    {-10, 6, 10, -11, -7, 12, -9, -7, 12, -8, 3, 7, 0, -12, 7, 3},
    {-11, -9, -10, -3, 11, 5, 3, 7, 8, -3, 6, -5, 0, -9, -4, -12},
  };
  static const int8_t tb1[LEARNER_HIDDEN_DIM] = {4, 8, -4, -4, 5, 3, -5, -3, 1, -8, 8, -3, -2, 4, 4, -8};
  static const int8_t tw2[LEARNER_OUTPUT_DIM][LEARNER_HIDDEN_DIM] = {
    {-4, -8, 1, 6, -6, -4, 0, 8, -6, 2, 0, 3, 5, -6, -6, 2},
    {20, -5, -5, -1, 2, 2, 6, -6, 3, -2, -3, 0, 8, 2, 0, -2},
    {50, 2, 4, 1, 8, 6, 0, -4, 3, 8, 22, 5, -8, 2, 12, -4},
    {12, 6, 4, -6, 5, 1, 2, -2, -5, -6, -5, 2, 2, 1, 2, 1},
    {8, 1, -3, -6, 8, -6, 4, 5, 5, 6, -4, 4, -3, -2, 6, -4},
    {-48, -5, 3, 1, 1, 5, -6, -2, -5, -8, -6, 5, 14, -6, -18, 8},
  };
  static const int8_t tb2[LEARNER_OUTPUT_DIM] = {-3, 12, 22, 3, 0, -22};
  memcpy(w1, tw1, sizeof(w1));
  memcpy(b1, tb1, sizeof(b1));
  memcpy(w2, tw2, sizeof(w2));
  memcpy(b2, tb2, sizeof(b2));
  trainSteps = 0;
  lastPreferred = 2;  // start biased toward nudge
}

void Learner::loadFromNVS() {
  Preferences p;
  p.begin("noby-learn", true);
  size_t core = sizeof(w1) + sizeof(b1) + sizeof(w2) + sizeof(b2) + sizeof(trainSteps);
  size_t expected = 1 + core;
  if (p.getBytesLength("weights") == expected) {
    uint8_t buf[1 + sizeof(w1) + sizeof(b1) + sizeof(w2) + sizeof(b2) + 4];
    p.getBytes("weights", buf, expected);
    if (buf[0] == 3) {
      size_t off = 1;
      memcpy(w1, buf + off, sizeof(w1)); off += sizeof(w1);
      memcpy(b1, buf + off, sizeof(b1)); off += sizeof(b1);
      memcpy(w2, buf + off, sizeof(w2)); off += sizeof(w2);
      memcpy(b2, buf + off, sizeof(b2)); off += sizeof(b2);
      memcpy(&trainSteps, buf + off, sizeof(trainSteps));
      Serial.printf("[LEARNER] Loaded v3 weights, %u train steps\n", trainSteps);
      p.end();
      return;
    }
  }
  Serial.println("[LEARNER] No compatible weights — using defaults");
  initDefaults();
  p.end();
}

void Learner::saveToNVS() {
  Preferences p;
  p.begin("noby-learn", false);
  uint8_t buf[1 + sizeof(w1) + sizeof(b1) + sizeof(w2) + sizeof(b2) + 4];
  size_t off = 0;
  buf[off++] = 3;
  memcpy(buf + off, w1, sizeof(w1)); off += sizeof(w1);
  memcpy(buf + off, b1, sizeof(b1)); off += sizeof(b1);
  memcpy(buf + off, w2, sizeof(w2)); off += sizeof(w2);
  memcpy(buf + off, b2, sizeof(b2)); off += sizeof(b2);
  memcpy(buf + off, &trainSteps, sizeof(trainSteps));
  p.putBytes("weights", buf, off + sizeof(trainSteps));
  p.end();
  Serial.printf("[LEARNER] Saved v3 weights, %u train steps\n", trainSteps);
}

void Learner::buildFeatures(float out[LEARNER_INPUT_DIM],
                            float recentTouchIntensity,
                            unsigned long msSinceInteraction,
                            bool motorsMoving,
                            float dualTouchRecent,
                            float longPetRecent) {
  out[0]  = soul.happiness  * 2.0f - 1.0f;
  out[1]  = soul.anger      * 2.0f - 1.0f;
  out[2]  = soul.fear       * 2.0f - 1.0f;
  out[3]  = soul.curiosity  * 2.0f - 1.0f;
  out[4]  = soul.energy     * 2.0f - 1.0f;
  out[5]  = soul.loneliness * 2.0f - 1.0f;
  out[6]  = soul.boredom    * 2.0f - 1.0f;
  out[7]  = soul.affection  * 2.0f - 1.0f;
  out[8]  = recentTouchIntensity * 2.0f - 1.0f;

  float t = (float)msSinceInteraction / 120000.0f;
  if (t > 1.0f) t = 1.0f;
  out[9]  = t * 2.0f - 1.0f;

  out[10] = motorsMoving ? 1.0f : -1.0f;
  out[11] = fmodf((float)millis() / 86400000.0f, 1.0f) * 2.0f - 1.0f;

  out[12] = dualTouchRecent * 2.0f - 1.0f;
  out[13] = longPetRecent   * 2.0f - 1.0f;

  out[14] = memory.traits.prefersPetting     ? 1.0f : -1.0f;
  out[15] = memory.traits.annoyedByDualTouch ? 1.0f : -1.0f;
}

int Learner::infer(const float features[LEARNER_INPUT_DIM]) {
  float h[LEARNER_HIDDEN_DIM];
  for (int j = 0; j < LEARNER_HIDDEN_DIM; j++) {
    float sum = dequant(b1[j]);
    for (int i = 0; i < LEARNER_INPUT_DIM; i++) {
      sum += dequant(w1[j][i]) * features[i];
    }
    h[j] = sum > 0.0f ? sum : 0.0f;
  }

  int best = 0;
  float bestVal = -1e9f;
  for (int o = 0; o < LEARNER_OUTPUT_DIM; o++) {
    float sum = dequant(b2[o]);
    for (int j = 0; j < LEARNER_HIDDEN_DIM; j++) {
      sum += dequant(w2[o][j]) * h[j];
    }
    if (sum > bestVal) {
      bestVal = sum;
      best = o;
    }
  }
  lastPreferred = (int8_t)best;
  return best;
}

void Learner::train(const float features[LEARNER_INPUT_DIM], int action, float reward) {
  if (action < 0 || action >= LEARNER_OUTPUT_DIM) return;
  if (fabsf(reward) < 0.01f) return;

  float h[LEARNER_HIDDEN_DIM];
  for (int j = 0; j < LEARNER_HIDDEN_DIM; j++) {
    float sum = dequant(b1[j]);
    for (int i = 0; i < LEARNER_INPUT_DIM; i++) {
      sum += dequant(w1[j][i]) * features[i];
    }
    h[j] = sum > 0.0f ? sum : 0.0f;
  }

  float lr = 0.08f * reward;

  for (int j = 0; j < LEARNER_HIDDEN_DIM; j++) {
    float delta = lr * h[j];
    int nw = (int)w2[action][j] + (int)(delta * WEIGHT_SCALE);
    w2[action][j] = clampI8(nw);
  }
  {
    int nb = (int)b2[action] + (int)(lr * WEIGHT_SCALE * 0.5f);
    b2[action] = clampI8(nb);
  }

  if (reward > 0.0f) {
    for (int j = 0; j < LEARNER_HIDDEN_DIM; j++) {
      if (h[j] <= 0.0f) continue;
      for (int i = 0; i < LEARNER_INPUT_DIM; i++) {
        float delta = 0.02f * reward * features[i] * h[j];
        int nw = (int)w1[j][i] + (int)(delta * WEIGHT_SCALE);
        w1[j][i] = clampI8(nw);
      }
    }
  }

  trainSteps++;
}
