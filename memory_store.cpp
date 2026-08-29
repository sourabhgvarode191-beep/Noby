#include "memory_store.h"
#include "learner.h"
#include <Preferences.h>
#include <string.h>

MemoryStore memory;

void MemoryStore::begin() {
  head = 0;
  count = 0;
  memset(ring, 0, sizeof(ring));
  loadTraits();
}

void MemoryStore::pushEvent(const Event& e) {
  ring[head] = e;
  head = (head + 1) % EVENT_LOG_SIZE;
  if (count < EVENT_LOG_SIZE) count++;
  updateTraitsFromEvent(e);
}

float MemoryStore::recentTouchIntensity(unsigned long windowMs) const {
  if (count == 0) return 0.0f;
  unsigned long now = millis();
  int hits = 0;
  int examined = 0;
  size_t idx = (head + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  for (size_t i = 0; i < count && examined < 80; i++) {
    if (now - ring[idx].timestamp > windowMs) break;
    if (ring[idx].touchMask != 0) hits++;
    examined++;
    idx = (idx + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  }
  if (examined == 0) return 0.0f;
  return (float)hits / (float)examined;
}

float MemoryStore::recentDualTouchRate(unsigned long windowMs) const {
  if (count == 0) return 0.0f;
  unsigned long now = millis();
  int hits = 0;
  int examined = 0;
  size_t idx = (head + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  for (size_t i = 0; i < count && examined < 80; i++) {
    if (now - ring[idx].timestamp > windowMs) break;
    if ((ring[idx].touchMask & 0x06) == 0x06) hits++;  // D33+D32
    examined++;
    idx = (idx + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  }
  if (examined == 0) return 0.0f;
  return (float)hits / (float)examined;
}

float MemoryStore::recentLongPetRate(unsigned long windowMs) const {
  if (count == 0) return 0.0f;
  unsigned long now = millis();
  int hits = 0;
  int examined = 0;
  size_t idx = (head + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  for (size_t i = 0; i < count && examined < 80; i++) {
    if (now - ring[idx].timestamp > windowMs) break;
    // Long pet ≈ high positive reward on single-plate touch
    if (ring[idx].rewardQ >= 70 && ring[idx].touchMask != 0 &&
        (ring[idx].touchMask & (ring[idx].touchMask - 1)) == 0) hits++;
    examined++;
    idx = (idx + EVENT_LOG_SIZE - 1) % EVENT_LOG_SIZE;
  }
  if (examined == 0) return 0.0f;
  return (float)hits / (float)examined;
}

void MemoryStore::updateTraitsFromEvent(const Event& e) {
  const float alpha = 0.05f;
  float hApprox = 0.5f;
  if (e.mood == 0 || e.mood == 1) hApprox = 0.85f;
  else if (e.mood == 14) hApprox = 0.7f;
  else if (e.mood == 8 || e.mood == 15) hApprox = 0.2f;

  traits.avgHappiness = traits.avgHappiness * (1.0f - alpha) + hApprox * alpha;
  traits.lifetimeInteractions++;

  if (e.rewardQ > 30) traits.prefersPetting = 1;
  if (e.rewardQ < -30 && (e.touchMask & 0x06) == 0x06) {
    traits.annoyedByDualTouch = 1;
  }
}

void MemoryStore::saveTraits() {
  Preferences p;
  p.begin("noby-traits", false);
  p.putBytes("traits", &traits, sizeof(traits));
  p.end();
}

void MemoryStore::loadTraits() {
  Preferences p;
  p.begin("noby-traits", true);
  if (p.getBytesLength("traits") == sizeof(traits)) {
    p.getBytes("traits", &traits, sizeof(traits));
    Serial.printf("[MEMORY] Loaded traits: interactions=%u avgH=%.2f\n",
                  traits.lifetimeInteractions, traits.avgHappiness);
  } else {
    memset(&traits, 0, sizeof(traits));
    traits.avgHappiness = 0.5f;
    traits.avgAnger     = 0.1f;
    traits.avgAffection = 0.3f;
    traits.version      = 1;
    Serial.println("[MEMORY] No saved traits — defaults");
  }
  p.end();
}

void MemoryStore::resetAll() {
  Preferences p;
  p.begin("noby-learn", false);
  p.clear();
  p.end();

  p.begin("noby-traits", false);
  p.clear();
  p.end();

  memset(&traits, 0, sizeof(traits));
  traits.avgHappiness = 0.5f;
  traits.avgAnger     = 0.1f;
  traits.avgAffection = 0.3f;
  traits.version      = 1;
  head = 0;
  count = 0;
  memset(ring, 0, sizeof(ring));

  learner.initDefaults();
  Serial.println("[MEMORY] All learned memory reset");
}
