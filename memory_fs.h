#pragma once

// ============================================================================
//  NobyOS 2.0 — LittleFS Persistent Storage (Config, Brain, Macros, Journal)
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

#define BRAIN_CTX_DIM 8
#define BRAIN_MAGIC   0x4E4F4232UL  // "NOB2"

struct BrainBlob {
  uint32_t   magic;
  uint16_t   version;
  uint16_t   crc16;
  float      weights[ACT_COUNT][BRAIN_CTX_DIM];
  uint32_t   actionCounts[ACT_COUNT];
  float      actionAvgReward[ACT_COUNT];
  RobotStats stats;
};

class MemoryFs {
public:
  bool begin();
  bool isMounted() const { return _mounted; }

  // Config
  void loadDefaultConfig(RobotConfig& cfg);
  bool loadConfig(RobotConfig& cfg);
  bool saveConfig(const RobotConfig& cfg);

  // Brain binary persistence
  void initDefaultBrain(BrainBlob& blob);
  bool loadBrain(BrainBlob& blob);
  bool saveBrain(const BrainBlob& blob);
  void resetBrain(BrainBlob& blob);

  // Macros (/macros/<name>.json)
  void seedDefaultMacros();
  int  listMacros(String names[], int maxNames);
  bool loadMacro(const char* name, MacroDef& out);
  bool saveMacro(const MacroDef& def);
  bool deleteMacro(const char* name);
  bool serializeMacroJson(const MacroDef& def, String& out);
  bool parseMacroJson(const String& json, MacroDef& out);

  // Rotating JSONL Journal
  void appendJournal(const char* kind, const char* detail);
  String readJournalTail(size_t maxBytes = 4096);
  void clearJournal();

  // Config JSON helpers
  String serializeConfigJson(const RobotConfig& cfg, bool maskPasswords = true);
  bool   applyConfigJson(const String& json, RobotConfig& cfg);

  // Sanitize macro/identifier name
  static void sanitizeName(const char* in, char* out, size_t outSize);
  static String jsonEscape(const char* s);

private:
  bool _mounted = false;
  uint16_t calcCrc16(const uint8_t* data, size_t len);
  String macroPath(const char* name);
};

extern MemoryFs memoryFs;
