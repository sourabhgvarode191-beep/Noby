#include <stdio.h>
#include <string.h>
#include <time.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "rtc_clock.h"

uint32_t g_mock_millis = 1000;
int64_t g_mock_timer_us = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

static int64_t makeUtc(int y, int mo, int d, int h, int m, int s) {
  struct tm t{};
  t.tm_year = y - 1900;
  t.tm_mon = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min = m;
  t.tm_sec = s;
  return (int64_t)timegm(&t);
}

int main() {
  memoryFs.begin();
  RobotConfig cfg;
  memoryFs.loadDefaultConfig(cfg);
  cfg.tzOffsetSec = 0; // Simplify epoch math for test

  AlarmItem alarms[MAX_ALARMS];
  memoryFs.loadDefaultAlarms(alarms);
  alarms[0].enabled = true;
  alarms[0].hour24 = 7;
  alarms[0].minute = 30;
  alarms[0].daysMask = 0; // One-time
  strlcpy(alarms[0].label, "Wake Up", sizeof(alarms[0].label));

  rtcClock.begin(&cfg, alarms);

  // 1) Early wake (07:29:10) must NOT ring and MUST request re-sleep
  g_mock_millis = 1000;
  rtcClock.setEpochManual(makeUtc(2026, 12, 31, 7, 29, 10));
  bool resleep = false;
  if (rtcClock.handleTimerWake(resleep) || !resleep) {
    printf("FAIL: early wake should not ring and should resleep (resleep=%d)\n", resleep);
    return 1;
  }

  // 2) Due wake (07:30:12, within late window) must ring with real label and disable one-time in alarms[]
  g_mock_millis = 2000;
  rtcClock.setEpochManual(makeUtc(2026, 12, 31, 7, 30, 12));
  resleep = false;
  if (!rtcClock.handleTimerWake(resleep) || resleep) {
    printf("FAIL: due wake did not ring\n");
    return 2;
  }
  ClockSnapshot cs;
  rtcClock.snapshot(cs);
  if (strcmp(cs.alarmLabel, "Wake Up") != 0) {
    printf("FAIL: expected label 'Wake Up', got '%s'\n", cs.alarmLabel);
    return 3;
  }
  if (alarms[0].enabled) {
    printf("FAIL: one-time alarm stayed enabled in single-source alarms[]\n");
    return 4;
  }

  // 3) Auto-stop after 60s
  bool lap = false, trig = false, autoStop = false;
  rtcClock.tick10ms(62000, lap, trig, &autoStop);
  if (!autoStop || rtcClock.isAlarmRinging()) {
    printf("FAIL: alarm did not auto-stop after 60s (autoStop=%d ringing=%d)\n",
           autoStop, rtcClock.isAlarmRinging());
    return 5;
  }

  // 4) Snooze for 5 min
  g_mock_millis = 63000;
  rtcClock.setEpochManual(makeUtc(2026, 12, 31, 7, 31, 0));
  strlcpy(alarms[0].label, "Wake Up", sizeof(alarms[0].label));
  alarms[0].enabled = true;
  alarms[0].minute = 31;
  rtcClock.handleTimerWake(resleep);
  rtcClock.snoozeAlarm(300);
  if (rtcClock.isAlarmRinging()) {
    printf("FAIL: snooze did not stop current ring\n");
    return 6;
  }
  g_mock_millis = 363000;
  rtcClock.setEpochManual(makeUtc(2026, 12, 31, 7, 36, 5));
  if (!rtcClock.handleTimerWake(resleep)) {
    printf("FAIL: snooze did not ring after 5 minutes\n");
    return 7;
  }

  printf("PASS: test_alarms\n");
  return 0;
}
