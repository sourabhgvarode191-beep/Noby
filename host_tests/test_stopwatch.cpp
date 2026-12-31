#include <stdio.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "rtc_clock.h"

uint32_t g_mock_millis = 1000;
int64_t g_mock_timer_us = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  memoryFs.begin();
  RobotConfig cfg;
  memoryFs.loadDefaultConfig(cfg);
  AlarmItem alarms[MAX_ALARMS];
  memoryFs.loadDefaultAlarms(alarms);
  rtcClock.begin(&cfg, alarms);

  // 1) Lap while NOT running must be ignored
  rtcClock.swReset();
  rtcClock.swLap(1000);
  if (rtcClock.swTotalLaps() != 0) {
    printf("FAIL: lap recorded while stopped!\n"); return 1;
  }

  // 2) Start, lap, stop using exact press timestamps
  rtcClock.swToggle(1000);
  rtcClock.swLap(1250);
  if (rtcClock.swTotalLaps() != 1 || rtcClock.swElapsedMs() != 250) {
    printf("FAIL: expected 1 lap at 250ms, got %u at %u\n",
           (unsigned)rtcClock.swTotalLaps(), (unsigned)rtcClock.swElapsedMs());
    return 2;
  }
  rtcClock.swToggle(1600);
  if (rtcClock.swIsRunning() || rtcClock.swElapsedMs() != 600) {
    printf("FAIL: expected stopped at 600ms, got run=%d ms=%u\n",
           rtcClock.swIsRunning(), (unsigned)rtcClock.swElapsedMs());
    return 3;
  }
  // Lap after stopping must be ignored
  rtcClock.swLap(2000);
  if (rtcClock.swTotalLaps() != 1) {
    printf("FAIL: lap recorded after stop!\n"); return 4;
  }

  printf("PASS: test_stopwatch\n");
  return 0;
}
