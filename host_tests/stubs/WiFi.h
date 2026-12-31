#pragma once
#include "Arduino.h"
#ifndef WL_CONNECTED
#define WL_CONNECTED 3
#endif
struct MockWiFi {
  int status() { return 0; }
};
static MockWiFi WiFi;
static inline void configTime(long, int, const char*, const char*) {}
static inline bool getLocalTime(struct tm*, uint32_t = 5000) { return false; }
