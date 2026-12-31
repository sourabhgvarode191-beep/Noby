#include <stdio.h>
#include <math.h>
#include <sys/time.h>
#include "Arduino.h"
#include "WiFi.h"
#include "LittleFS.h"
#include "rtc_clock.h"

uint32_t g_mock_millis = 1000;
int64_t g_mock_timer_us = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

static int64_t g_mock_wall_us = 1759999900LL * 1000000LL;
extern "C" int __wrap_gettimeofday(struct timeval* tv, void* tz) {
  (void)tz;
  if (tv) {
    tv->tv_sec = (time_t)(g_mock_wall_us / 1000000LL);
    tv->tv_usec = (suseconds_t)(g_mock_wall_us % 1000000LL);
  }
  return 0;
}
extern "C" int __wrap_settimeofday(const struct timeval* tv, const void* tz) {
  (void)tz;
  if (tv) g_mock_wall_us = (int64_t)tv->tv_sec * 1000000LL + (int64_t)tv->tv_usec;
  return 0;
}

static void advanceMillis(unsigned long ms) {
  g_mock_millis += (uint32_t)ms;
  g_mock_timer_us += (int64_t)ms * 1000LL;
}

int main() {
  nobyDelayHook() = advanceMillis;
  nobyMockWifiStatus() = WL_CONNECTED;
  nobyMockLocalTimeOk() = true; // Simulate getLocalTime() returning robot's own time immediately!

  memoryFs.begin();
  RobotConfig cfg;
  memoryFs.loadDefaultConfig(cfg);
  AlarmItem alarms[MAX_ALARMS];
  memoryFs.loadDefaultAlarms(alarms);
  rtcClock.begin(&cfg, alarms);

  // 1) Set manual time, then call syncFromNtp WITHOUT SNTP callback firing -> must FAIL (no fake sync!)
  g_mock_timer_us = 1000000LL;
  rtcClock.setEpochManual(1760000000LL);
  bool ok = rtcClock.syncFromNtp("pool.ntp.org");
  ClockSnapshot cs;
  rtcClock.snapshot(cs);
  if (ok || cs.ntpSynced || cs.syncCount != 0) {
    printf("FAIL: fake NTP sync accepted! ok=%d synced=%d count=%u\n", ok, cs.ntpSynced, (unsigned)cs.syncCount);
    return 1;
  }

  // 2) Real SNTP callback fires -> accepted & anchored; awake-only period does NOT alter rtcScale
  int64_t t0 = 1760000100LL;
  int64_t tu0 = g_mock_timer_us;
  rtcClock.onNtpSyncTime(t0, tu0);
  bool lap = false, trig = false;
  rtcClock.tick10ms(g_mock_millis, lap, trig);
  rtcClock.snapshot(cs);
  if (!cs.ntpSynced || cs.syncCount != 1 || fabsf(cs.rtcScale - 1.0f) > 1e-6f) {
    printf("FAIL: first real NTP sync failed! synced=%d count=%u scale=%f\n", cs.ntpSynced, (unsigned)cs.syncCount, cs.rtcScale);
    return 2;
  }

  // 3) Advance 10s awake, enter sleep, simulate RC clock running fast (1001s raw for 1000s real), wake & sync
  g_mock_timer_us += 10000000LL;
  struct timeval tv = { (time_t)(t0 + 10), 0 };
  settimeofday(&tv, nullptr);
  rtcClock.prepareForSleep();

  // Simulated deep sleep: raw RTC clock advances 1001s, real wall time advances 1000s
  tv.tv_sec = (time_t)(t0 + 10 + 1001);
  settimeofday(&tv, nullptr);
  g_mock_timer_us = 500000LL; // esp_timer resets across deep sleep
  rtcClock.begin(&cfg, alarms);

  // Sync callback fires at true time t0 + 1010
  rtcClock.onNtpSyncTime(t0 + 1010, g_mock_timer_us);
  rtcClock.tick10ms(g_mock_millis, lap, trig);
  rtcClock.snapshot(cs);
  if (cs.syncCount != 2 || cs.rtcScale >= 1.0f || cs.rtcScale < 0.99f) {
    printf("FAIL: deep-sleep rtcScale did not learn < 1.0! count=%u scale=%f\n", (unsigned)cs.syncCount, cs.rtcScale);
    return 3;
  }

  // 4) Subsequent background SNTP update shifts gettimeofday() underneath -> awake time follows anchor cleanly
  tv.tv_sec = (time_t)(t0 + 5000); // bogus jump in gettimeofday
  settimeofday(&tv, nullptr);
  g_mock_timer_us += 5000000LL; // 5s awake later
  int64_t nowEp = rtcClock.getNowEpoch();
  if (nowEp != t0 + 1015) {
    printf("FAIL: awake clock jumped with gettimeofday! expected=%lld got=%lld\n",
           (long long)(t0 + 1015), (long long)nowEp);
    return 4;
  }

  // Automatic SNTP update fires -> cleanly re-anchors to new time without breaking
  rtcClock.onNtpSyncTime(t0 + 1020, g_mock_timer_us);
  rtcClock.tick10ms(g_mock_millis, lap, trig);
  if (rtcClock.getNowEpoch() != t0 + 1020) {
    printf("FAIL: auto SNTP update did not re-anchor\n");
    return 5;
  }

  printf("PASS: test_ntp_drift (learned scale=%.6f)\n", cs.rtcScale);
  return 0;
}
