#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Brownout-Safe LittleFS Storage (Config, Wi-Fi, Alarms, RTC)
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#ifdef ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

struct ClockPersist {
  double   rtcScale;
  int64_t  lastNtpEpoch;
  int64_t  lastSavedEpoch;
  uint32_t syncCount;
  int32_t  lastErrMs;
};

class MemoryFs {
public:
  bool begin();
  bool isMounted() const { return _mounted; }
  void lock();    // Recursive FS mutex (no-op on host / before begin)
  void unlock();

  // Config
  void   loadDefaultConfig(RobotConfig& cfg);
  bool   loadConfig(RobotConfig& cfg);
  bool   saveConfig(const RobotConfig& cfg);
  String serializeConfigJson(const RobotConfig& cfg);      // Masked (safe for clients)
  String serializeConfigForFlash(const RobotConfig& cfg);  // Unmasked (flash persistence only)
  bool   applyConfigJson(const String& json, RobotConfig& cfg);

  // Dynamic Multi-Wi-Fi Profiles (/wifi.json — up to MAX_WIFI_PROFILES)
  int    loadWifiList(WifiProfile list[], int maxCount);
  bool   saveWifiList(const WifiProfile list[], int count);
  bool   hasSavedWifi(const WifiProfile list[], int count) const;
  String serializeWifiJson(const WifiProfile list[], int count, bool maskPass = true);
  int    applyWifiJson(const String& json, const WifiProfile oldList[], int oldCount, WifiProfile outList[], int maxCount);

  // Alarms
  void   loadDefaultAlarms(AlarmItem alarms[MAX_ALARMS]);
  bool   loadAlarms(AlarmItem alarms[MAX_ALARMS]);
  bool   saveAlarms(const AlarmItem alarms[MAX_ALARMS]);
  String serializeAlarmsJson(const AlarmItem alarms[MAX_ALARMS]);
  bool   applyAlarmsJson(const String& json, AlarmItem alarms[MAX_ALARMS]);

  // RTC Drift-AI Calibration
  bool   loadClockPersist(ClockPersist& cp);
  bool   saveClockPersist(const ClockPersist& cp);

  static String jsonEscape(const char* s);
  static bool   isValidJson(const char* s);
  static bool   isValidPin(const char* s);
  static bool   constTimeEq(const char* a, const char* b);
  static void   generateRandomPin(char out[7]);
  static void   generateRandomApPass(char out[11]);

private:
  bool _mounted = false;
#ifdef ESP32
  SemaphoreHandle_t _fsMutex = nullptr;
#endif
  bool atomicWriteFile(const char* path, const String& content);
};

extern MemoryFs memoryFs;
