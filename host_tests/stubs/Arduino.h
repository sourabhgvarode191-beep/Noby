#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>

#ifndef LOW
#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#endif
#ifndef RTC_DATA_ATTR
#define RTC_DATA_ATTR
#endif
#ifndef WL_CONNECTED
#define WL_CONNECTED 3
#endif
#ifndef strlcpy
static inline size_t noby_strlcpy(char* dst, const char* src, size_t siz) {
  if (!src) { if (siz) dst[0] = '\0'; return 0; }
  size_t len = strlen(src);
  if (siz > 0) {
    size_t n = (len >= siz) ? (siz - 1) : len;
    memcpy(dst, src, n);
    dst[n] = '\0';
  }
  return len;
}
#define strlcpy noby_strlcpy
#endif

extern uint32_t g_mock_millis;
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m)  ((void)(m))
static inline void (*&nobyDelayHook())(unsigned long) {
  static void (*hook)(unsigned long) = nullptr;
  return hook;
}
static inline unsigned long millis() { return g_mock_millis; }
static inline void delay(unsigned long ms) { if (nobyDelayHook()) nobyDelayHook()(ms); }
static inline void delayMicroseconds(unsigned int) {}
static inline void pinMode(uint8_t, uint8_t) {}
static inline void digitalWrite(uint8_t, uint8_t) {}
static inline void ledcAttach(uint8_t, uint32_t, uint8_t) {}
static inline void ledcWrite(uint8_t, uint32_t) {}
static inline void ledcChangeFrequency(uint8_t, uint32_t, uint8_t) {}
static inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

extern uint16_t g_mock_touch[40];
static inline uint16_t touchRead(uint8_t pin) { return (pin < 40) ? g_mock_touch[pin] : 1500; }
static inline void touchSleepWakeUpEnable(uint8_t, uint16_t) {}

class String : public std::string {
public:
  using std::string::string;
  String() : std::string() {}
  String(const std::string& s) : std::string(s) {}
  String(const char* s) : std::string(s ? s : "") {}
  String(int v) : std::string(std::to_string(v)) {}
  String(unsigned int v) : std::string(std::to_string(v)) {}
  String(long v) : std::string(std::to_string(v)) {}
  String(unsigned long v) : std::string(std::to_string(v)) {}
  String(float v, int dec = 2) {
    char b[64];
    snprintf(b, sizeof(b), "%.*f", dec, (double)v);
    assign(b);
  }
  String(double v, int dec = 2) {
    char b[64];
    snprintf(b, sizeof(b), "%.*f", dec, v);
    assign(b);
  }
  String substring(size_t a, size_t b = npos) const {
    if (a >= size()) return String("");
    return String(substr(a, (b == npos) ? npos : (b - a)));
  }
  int indexOf(const char* s) const {
    size_t p = find(s);
    return (p == npos) ? -1 : (int)p;
  }
  String& operator+=(const String& rhs) { append(rhs); return *this; }
  String& operator+=(const char* rhs) { if (rhs) append(rhs); return *this; }
  String& operator+=(char c) { push_back(c); return *this; }
  friend String operator+(const String& a, const String& b) { return String(std::string(a) + std::string(b)); }
  friend String operator+(const String& a, const char* b) { return String(std::string(a) + (b ? b : "")); }
  friend String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + std::string(b)); }
};

struct MockSerial {
  void begin(unsigned long) {}
  void flush() {}
  void print(const char*) {}
  void println(const char*) {}
  void printf(const char*, ...) {}
};
static MockSerial Serial;
