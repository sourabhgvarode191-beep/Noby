#include <assert.h>
#include <stdio.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "robot_types.h"
#include "motion_engine.h"
#include "rtc_clock.h"

uint32_t g_mock_millis = 1000;
int64_t g_mock_timer_us = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  RobotConfig cfg;
  memoryFs.begin();
  memoryFs.loadDefaultConfig(cfg);
  AlarmItem alarms[MAX_ALARMS];
  memoryFs.loadDefaultAlarms(alarms);

  // 1) MotionEngine: stored _lastManualMs is now + 3 (1003 vs 1000)
  motion.begin(&cfg);
  g_mock_millis = 1003;
  motion.setManualDrive(0, 80); // stores _lastManualMs = 1003
  motion.tick10ms(1000);        // loop()'s captured now = 1000
  if (!motion.isManualDriving()) {
    printf("FAIL: MotionEngine stopped prematurely when _lastManualMs = now + 3\n");
    return 1;
  }

  // 2) MotionEngine: real deadman still fires after > 700ms
  motion.tick10ms(1704);
  if (motion.isManualDriving()) {
    printf("FAIL: MotionEngine deadman did not fire after 701ms\n");
    return 2;
  }

  // 3) RtcClock countdown: stored _cdLastTickMs is now + 3
  rtcClock.begin(&cfg, alarms);
  rtcClock.cdSet(0, 5, 0);
  g_mock_millis = 2003;
  rtcClock.cdToggle(); // stores _cdLastTickMs = 2003
  bool lap = false, alm = false;
  rtcClock.tick10ms(2000, lap, alm);
  ClockSnapshot cs;
  rtcClock.snapshot(cs);
  if (cs.cdFinished || cs.cdRemainMs != 300000UL || !cs.cdRunning) {
    printf("FAIL: Countdown jumped! finished=%d running=%d remain=%u\n",
           cs.cdFinished, cs.cdRunning, (unsigned)cs.cdRemainMs);
    return 3;
  }

  // 4) RtcClock stopwatch: stored _swLastTickMs is now + 3
  rtcClock.swReset();
  g_mock_millis = 3003;
  rtcClock.swToggle(); // stores _swLastTickMs = 3003
  rtcClock.tick10ms(3000, lap, alm);
  if (rtcClock.swElapsedMs() != 0) {
    printf("FAIL: Stopwatch jumped! elapsed=%u\n", (unsigned)rtcClock.swElapsedMs());
    return 4;
  }
  rtcClock.tick10ms(3013, lap, alm);
  if (rtcClock.swElapsedMs() != 10) {
    printf("FAIL: Stopwatch expected 10ms after 3013-3003, got %u\n", (unsigned)rtcClock.swElapsedMs());
    return 5;
  }

  // 5) 32-bit wrap-around check
  g_mock_millis = 0xFFFFFFFCUL;
  motion.setManualDrive(0, 60);
  motion.tick10ms(0x00000010UL); // 20ms later
  if (!motion.isManualDriving()) {
    printf("FAIL: MotionEngine wrap-around failed\n");
    return 6;
  }
  motion.tick10ms(0x00000300UL); // > 700ms later
  if (motion.isManualDriving()) {
    printf("FAIL: MotionEngine wrap-around deadman failed\n");
    return 7;
  }

  printf("PASS: test_time_underflow\n");
  return 0;
}
