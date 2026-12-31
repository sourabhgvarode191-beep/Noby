#pragma once
#include "Arduino.h"
#ifndef WL_CONNECTED
#define WL_CONNECTED 3
#endif
static inline int& nobyMockWifiStatus() { static int s = 0; return s; }
static inline bool& nobyMockLocalTimeOk() { static bool b = false; return b; }
struct MockWiFi {
  int status() { return nobyMockWifiStatus(); }
};
static MockWiFi WiFi;
static inline void configTime(long, int, const char*, const char*) {}
static inline bool getLocalTime(struct tm*, uint32_t = 5000) { return nobyMockLocalTimeOk(); }
