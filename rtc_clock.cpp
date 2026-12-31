#include "rtc_clock.h"
#include <sys/time.h>
#include <time.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <esp_timer.h>
#include <string.h>
#include <math.h>
#ifdef ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

RtcClock rtcClock;

// ---- Survives ESP32 Deep Sleep (RTC Slow Memory) ----
#define RTC_STATE_MAGIC 0x4E423335UL  // "NB35"
RTC_DATA_ATTR static uint32_t s_rtcMagic             = 0;
RTC_DATA_ATTR static bool     s_hasAnchor            = false;
RTC_DATA_ATTR static int64_t  s_anchorEpoch          = 0;   // UTC epoch at wake/sync anchor
RTC_DATA_ATTR static int64_t  s_lastNtpEpoch         = 0;   // pure NTP epoch for sleep drift math
RTC_DATA_ATTR static int64_t  s_lastMonoEp           = 0;   // strictly monotonic guard
RTC_DATA_ATTR static double   s_rtcScale             = 1.0; // learned DEEP-SLEEP RC oscillator scale only
RTC_DATA_ATTR static uint32_t s_syncCount            = 0;
RTC_DATA_ATTR static int32_t  s_lastErrMs            = 0;
RTC_DATA_ATTR static bool     s_ntpSynced            = false;
RTC_DATA_ATTR static bool     s_timeValid            = false;
RTC_DATA_ATTR static bool     s_sleepValid           = false;
RTC_DATA_ATTR static int64_t  s_sleepEnterSysUs      = 0;
RTC_DATA_ATTR static int64_t  s_sleepEnterEpoch      = 0;
RTC_DATA_ATTR static int64_t  s_sleepAwakeSecAtEnter = 0;
RTC_DATA_ATTR static int64_t  s_sleepRawUsSinceSync  = 0;
RTC_DATA_ATTR static int64_t  s_awakeSecSinceSync    = 0;
RTC_DATA_ATTR static bool     s_snoozeActive         = false;
RTC_DATA_ATTR static int64_t  s_snoozeEpoch          = 0;
RTC_DATA_ATTR static char     s_snoozeLabel[16]      = {0};
RTC_DATA_ATTR static int64_t  s_cdWakeEpoch          = 0;

static const uint32_t ALARM_AUTO_STOP_MS  = 60000UL;
static const int64_t  ALARM_LATE_WINDOW_S = 180LL;

static int64_t       s_awakeAnchorTimerUs = 0;
static int64_t       s_awakeAnchorEp      = 0;
static unsigned long s_lastSaveMs         = 0;
static bool          s_sntpCbRegistered   = false;
static portMUX_TYPE  s_ntpMux             = portMUX_INITIALIZER_UNLOCKED;
static volatile bool     s_cbPending      = false;
static volatile uint32_t s_cbSeq          = 0;
static volatile int64_t  s_cbEpoch        = 0;
static volatile int64_t  s_cbTimerUs      = 0;

#ifdef ESP32
// Cross-core guard for RTC anchor/persist state (Core 0 SNTP/manual setters vs
// Core 1 tick10ms). Recursive mutex (not a portMUX spinlock) so it is safe to
// hold across memoryFs.saveClockPersist()/LittleFS and nested savePersist()
// calls from applyPendingNtpSync()/setEpochManual().
static SemaphoreHandle_t s_clockMutex = nullptr;

static SemaphoreHandle_t clockMutex() {
  return s_clockMutex;
}

struct ClockLock {
  ClockLock() : _m(clockMutex()) { if (_m) xSemaphoreTakeRecursive(_m, portMAX_DELAY); }
  ~ClockLock() { if (_m) xSemaphoreGiveRecursive(_m); }
  ClockLock(const ClockLock&) = delete;
  ClockLock& operator=(const ClockLock&) = delete;
  SemaphoreHandle_t _m;
};
#else
struct ClockLock {};
#endif

static void nobySntpNotifyCb(struct timeval* tv) {
  if (!tv || tv->tv_sec <= 1700000000) return;
  rtcClock.onNtpSyncTime((int64_t)tv->tv_sec, esp_timer_get_time());
}

int64_t RtcClock::sysNowUs() const {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000000LL + (int64_t)tv.tv_usec;
}

int64_t RtcClock::timerNowUs() const {
  return esp_timer_get_time();
}

void RtcClock::begin(const RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS]) {
#ifdef ESP32
  if (!s_clockMutex) s_clockMutex = xSemaphoreCreateRecursiveMutex();
#endif
  _cfg = cfg;
  _alarms = alarms;

  if (s_rtcMagic != RTC_STATE_MAGIC) {
    // Cold boot / battery drop — restore learned deep-sleep drift & last saved clock from LittleFS
    s_rtcMagic             = RTC_STATE_MAGIC;
    s_hasAnchor            = false;
    s_anchorEpoch          = 0;
    s_lastNtpEpoch         = 0;
    s_lastMonoEp           = 0;
    s_rtcScale             = 1.0;
    s_syncCount            = 0;
    s_lastErrMs            = 0;
    s_ntpSynced            = false;
    s_timeValid            = false;
    s_sleepValid           = false;
    s_sleepEnterSysUs      = 0;
    s_sleepEnterEpoch      = 0;
    s_sleepAwakeSecAtEnter = 0;
    s_sleepRawUsSinceSync  = 0;
    s_awakeSecSinceSync    = 0;
    s_snoozeActive         = false;
    s_snoozeEpoch          = 0;
    s_snoozeLabel[0]       = '\0';
    s_cdWakeEpoch          = 0;

    ClockPersist cp;
    if (memoryFs.loadClockPersist(cp)) {
      s_rtcScale     = cp.rtcScale;
      s_syncCount    = cp.syncCount;
      s_lastErrMs    = cp.lastErrMs;
      s_lastNtpEpoch = cp.lastNtpEpoch;
      int64_t bestEp = (cp.lastSavedEpoch > cp.lastNtpEpoch) ? cp.lastSavedEpoch : cp.lastNtpEpoch;
      if (bestEp > 1700000000LL) {
        s_anchorEpoch = bestEp;
        s_lastMonoEp  = bestEp;
        s_hasAnchor   = true;
      }
    }
  } else if (s_sleepValid && s_hasAnchor) {
    // Woke from deep sleep: apply learned RC-oscillator drift scale strictly to deep-sleep time!
    int64_t rawSleepUs = sysNowUs() - s_sleepEnterSysUs;
    if (rawSleepUs > 0) {
      double corrSec = ((double)rawSleepUs / 1000000.0) * s_rtcScale;
      s_anchorEpoch = s_sleepEnterEpoch + (int64_t)llround(corrSec);
      if (s_anchorEpoch < s_lastMonoEp) s_anchorEpoch = s_lastMonoEp;
      s_lastMonoEp = s_anchorEpoch;
      s_sleepRawUsSinceSync += rawSleepUs;
      s_awakeSecSinceSync = s_sleepAwakeSecAtEnter;
    }
    s_sleepValid = false;
  }

  s_awakeAnchorTimerUs = timerNowUs();
  s_awakeAnchorEp      = s_hasAnchor ? s_anchorEpoch : (sysNowUs() / 1000000LL);
  s_lastSaveMs         = millis();
}

void RtcClock::prepareForSleep() {
  int64_t nowEp = getNowEpoch();
  s_sleepEnterSysUs = sysNowUs();
  s_sleepEnterEpoch = nowEp;
  int64_t awakeDtUs = timerNowUs() - s_awakeAnchorTimerUs;
  s_sleepAwakeSecAtEnter = s_awakeSecSinceSync + (awakeDtUs > 0 ? (awakeDtUs / 1000000LL) : 0LL);
  s_sleepValid = true;
  if (_cdRunning && _cdRemainMs > 0) {
    s_cdWakeEpoch = nowEp + (int64_t)((_cdRemainMs + 999UL) / 1000UL);
  } else {
    s_cdWakeEpoch = 0;
  }
}

void RtcClock::reloadAlarms(const AlarmItem alarms[MAX_ALARMS]) {
  if (_alarms && alarms && alarms != _alarms) {
    memcpy(_alarms, alarms, sizeof(AlarmItem) * MAX_ALARMS);
  }
}

int64_t RtcClock::getNowEpoch() const {
  if (!s_hasAnchor) {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (int64_t)tv.tv_sec;
  }
  // While awake, advance strictly from monotonic XTAL timer (immune to SNTP settimeofday jumps
  // and completely separated from deep-sleep RC oscillator drift scaling).
  int64_t dtUs = timerNowUs() - s_awakeAnchorTimerUs;
  int64_t ep = s_awakeAnchorEp + (dtUs > 0 ? (dtUs / 1000000LL) : 0LL);
  if (ep < s_lastMonoEp) ep = s_lastMonoEp;
  return ep;
}

void RtcClock::setEpochManual(int64_t utcEpoch) {
  if (utcEpoch < 1700000000LL) return;
  ClockLock lock;
  s_anchorEpoch        = utcEpoch;
  s_lastMonoEp         = utcEpoch;
  s_hasAnchor          = true;
  s_timeValid          = true;
  s_awakeAnchorTimerUs = timerNowUs();
  s_awakeAnchorEp      = utcEpoch;
  s_sleepRawUsSinceSync = 0;
  s_awakeSecSinceSync   = 0;
  struct timeval tv = { (time_t)utcEpoch, 0 };
  settimeofday(&tv, nullptr);
  savePersist();
}

void RtcClock::onNtpSyncTime(int64_t utcEpoch, int64_t timerUs) {
  if (utcEpoch <= 1700000000LL) return;
  portENTER_CRITICAL(&s_ntpMux);
  s_cbEpoch = utcEpoch;
  s_cbTimerUs = timerUs;
  s_cbSeq++;
  s_cbPending = true;
  portEXIT_CRITICAL(&s_ntpMux);
}

void RtcClock::applyPendingNtpSync() {
  bool pending = false;
  int64_t ntpEpoch = 0;
  int64_t cbTimerUs = 0;
  portENTER_CRITICAL(&s_ntpMux);
  if (s_cbPending) {
    pending = true;
    ntpEpoch = s_cbEpoch;
    cbTimerUs = s_cbTimerUs;
    s_cbPending = false;
  }
  portEXIT_CRITICAL(&s_ntpMux);
  if (!pending || ntpEpoch <= 1700000000LL) return;

  ClockLock lock;  // Recursive: savePersist() below re-takes it on this task.
  // Compute prediction at callback instant using XTAL awake anchor (not affected by settimeofday)
  int64_t dtSinceAnchorUs = cbTimerUs - s_awakeAnchorTimerUs;
  int64_t predAtCb = s_awakeAnchorEp + (dtSinceAnchorUs > 0 ? (dtSinceAnchorUs / 1000000LL) : 0LL);

  if (s_hasAnchor && s_ntpSynced && s_lastNtpEpoch > 1700000000LL) {
    s_lastErrMs = (int32_t)llround(((double)predAtCb - (double)ntpEpoch) * 1000.0);

    // Update s_rtcScale strictly from accumulated DEEP-SLEEP RC oscillator intervals
    if (s_sleepRawUsSinceSync >= 60000000LL) {
      double awakeSec = (double)s_awakeSecSinceSync + (dtSinceAnchorUs > 0 ? (double)dtSinceAnchorUs / 1000000.0 : 0.0);
      double totalRealSec = (double)(ntpEpoch - s_lastNtpEpoch);
      double trueSleepSec = totalRealSec - awakeSec;
      double rawSleepSec  = (double)s_sleepRawUsSinceSync / 1000000.0;
      if (trueSleepSec >= 60.0 && rawSleepSec >= 60.0) {
        double measuredScale = trueSleepSec / rawSleepSec;
        if (measuredScale > 0.90 && measuredScale < 1.10) {
          double alpha = (s_syncCount < 4) ? 0.35 : 0.20;
          s_rtcScale = s_rtcScale * (1.0 - alpha) + measuredScale * alpha;
        }
      }
    }
  }

  s_anchorEpoch         = ntpEpoch;
  s_lastNtpEpoch        = ntpEpoch;
  s_lastMonoEp          = ntpEpoch;
  s_awakeAnchorEp       = ntpEpoch;
  s_awakeAnchorTimerUs  = cbTimerUs;
  s_sleepRawUsSinceSync = 0;
  s_awakeSecSinceSync   = 0;
  s_hasAnchor           = true;
  s_ntpSynced           = true;
  s_timeValid           = true;
  s_syncCount++;
  savePersist();
}

bool RtcClock::syncFromNtp(const char* server) {
  if (WiFi.status() != WL_CONNECTED) return false;
  const char* srv = (server && server[0]) ? server : DEFAULT_NTP_SERVER;

  if (!s_sntpCbRegistered) {
    sntp_set_time_sync_notification_cb(nobySntpNotifyCb);
    s_sntpCbRegistered = true;
  }

  portENTER_CRITICAL(&s_ntpMux);
  uint32_t seqBefore = s_cbSeq;
  portEXIT_CRITICAL(&s_ntpMux);

  configTime(0, 0, srv, DEFAULT_NTP_FALLBACK);

  // Accept sync strictly when SNTP notification callback fires (never trust getLocalTime alone!)
  uint32_t startMs = (uint32_t)millis();
  while (elapsedMs((uint32_t)millis(), startMs) < 6000UL) {
    portENTER_CRITICAL(&s_ntpMux);
    uint32_t curSeq = s_cbSeq;
    portEXIT_CRITICAL(&s_ntpMux);
    if (curSeq != seqBefore) {
      applyPendingNtpSync();
      return true;
    }
    delay(100);
  }
  return false;
}

void RtcClock::savePersist() {
  ClockLock lock;  // Held across saveClockPersist() (recursive mutex, not a spinlock).
  int64_t curEp = getNowEpoch();
  s_lastMonoEp = curEp;
  ClockPersist cp;
  cp.rtcScale       = s_rtcScale;
  cp.lastNtpEpoch   = s_lastNtpEpoch;
  cp.lastSavedEpoch = curEp;
  cp.syncCount      = s_syncCount;
  cp.lastErrMs      = s_lastErrMs;
  memoryFs.saveClockPersist(cp);
}

void RtcClock::computeNextAlarm(int64_t localEpoch, bool& found, uint8_t& h12, uint8_t& min, bool& pm, int64_t& secsOut) const {
  found = false;
  secsOut = 0x7FFFFFFFLL;
  h12 = 12; min = 0; pm = false;
  if (localEpoch < 1000000LL) return;

  time_t lt = (time_t)localEpoch;
  struct tm cur;
  gmtime_r(&lt, &cur);
  int curSecOfDay = cur.tm_hour * 3600 + cur.tm_min * 60 + cur.tm_sec;

  if (s_snoozeActive) {
    int32_t tz = _cfg ? _cfg->tzOffsetSec : DEFAULT_TZ_OFFSET_S;
    int64_t snzLocal = s_snoozeEpoch + tz;
    int64_t delta = snzLocal - localEpoch;
    if (delta > 0 && delta < secsOut) {
      secsOut = delta;
      found = true;
      time_t slt = (time_t)snzLocal;
      struct tm st;
      gmtime_r(&slt, &st);
      uint8_t h24 = (uint8_t)st.tm_hour;
      pm = (h24 >= 12);
      h12 = h24 % 12;
      if (h12 == 0) h12 = 12;
      min = (uint8_t)st.tm_min;
    }
  }

  if (!_alarms) return;
  for (int i = 0; i < MAX_ALARMS; i++) {
    if (!_alarms[i].enabled) continue;
    int alarmSecOfDay = _alarms[i].hour24 * 3600 + _alarms[i].minute * 60;
    for (int d = 0; d <= 7; d++) {
      int wday = (cur.tm_wday + d) % 7;
      bool dayOk = (_alarms[i].daysMask == 0) || ((_alarms[i].daysMask & (1 << wday)) != 0);
      if (!dayOk) continue;
      int64_t delta = (int64_t)d * 86400LL + (int64_t)(alarmSecOfDay - curSecOfDay);
      if (delta <= 2) continue; // Already passed or current second
      if (delta < secsOut) {
        secsOut = delta;
        found = true;
        uint8_t h24 = _alarms[i].hour24;
        pm = (h24 >= 12);
        h12 = h24 % 12;
        if (h12 == 0) h12 = 12;
        min = _alarms[i].minute;
      }
      break;
    }
  }
}

int64_t RtcClock::secondsUntilNextAlarm() const {
  int32_t tz = _cfg ? _cfg->tzOffsetSec : DEFAULT_TZ_OFFSET_S;
  int64_t localEp = getNowEpoch() + tz;
  bool found; uint8_t h12, min; bool pm; int64_t secs;
  computeNextAlarm(localEp, found, h12, min, pm, secs);
  return found ? secs : -1;
}

uint64_t RtcClock::getNextAlarmWakeUs() const {
  int64_t secs = secondsUntilNextAlarm();
  if (s_cdWakeEpoch > 0) {
    int64_t cdSecs = s_cdWakeEpoch - getNowEpoch();
    if (cdSecs > 0 && (secs <= 0 || cdSecs < secs)) secs = cdSecs;
  }
  if (secs <= 0) return 0;
  // Wake right on time (handleTimerWake re-checks real epoch and sleeps again if early)
  int64_t wakeS = (secs > 2) ? (secs - 1) : secs;
  return (uint64_t)wakeS * 1000000ULL;
}

void RtcClock::checkAlarms(int64_t localEpoch) {
  if (_alarmRinging || localEpoch < 1700000000LL) return;

  if (s_snoozeActive) {
    int64_t nowUtc = getNowEpoch();
    int64_t diff = nowUtc - s_snoozeEpoch;
    if (diff >= 0 && diff <= ALARM_LATE_WINDOW_S) {
      s_snoozeActive = false;
      _alarmRinging = true;
      _alarmRingStartMs = (uint32_t)millis();
      _lastAlarmTriggerMin = localEpoch / 60LL;
      strlcpy(_alarmLabel, s_snoozeLabel[0] ? s_snoozeLabel : "ALARM", sizeof(_alarmLabel));
      _pendingAlarmTrig = true;
      return;
    } else if (diff > ALARM_LATE_WINDOW_S) {
      s_snoozeActive = false;
    }
  }

  if (!_alarms) return;
  int64_t minuteBucket = localEpoch / 60LL;
  if (minuteBucket == _lastAlarmTriggerMin) return;

  time_t lt = (time_t)localEpoch;
  struct tm cur;
  gmtime_r(&lt, &cur);

  for (int i = 0; i < MAX_ALARMS; i++) {
    if (!_alarms[i].enabled) continue;
    bool dayOk = (_alarms[i].daysMask == 0) || ((_alarms[i].daysMask & (1 << cur.tm_wday)) != 0);
    if (dayOk && cur.tm_hour == _alarms[i].hour24 && cur.tm_min == _alarms[i].minute && cur.tm_sec <= 30) {
      _alarmRinging = true;
      _alarmRingStartMs = (uint32_t)millis();
      _lastAlarmTriggerMin = minuteBucket;
      strlcpy(_alarmLabel, _alarms[i].label[0] ? _alarms[i].label : "ALARM", sizeof(_alarmLabel));
      _pendingAlarmTrig = true;
      if (_alarms[i].daysMask == 0) {
        _alarms[i].enabled = false;
        memoryFs.saveAlarms(_alarms);
      }
      break;
    }
  }
}

bool RtcClock::handleTimerWake(bool& outShouldResleep) {
  outShouldResleep = false;
  int64_t nowUtc = getNowEpoch();
  int32_t tz = _cfg ? _cfg->tzOffsetSec : DEFAULT_TZ_OFFSET_S;
  int64_t localEp = nowUtc + tz;

  if (localEp < 1700000000LL) {
    return false;
  }

  // Check countdown wake scheduled before sleep
  if (s_cdWakeEpoch > 0) {
    int64_t diff = nowUtc - s_cdWakeEpoch;
    if (diff >= 0 && diff <= ALARM_LATE_WINDOW_S) {
      s_cdWakeEpoch = 0;
      _cdRemainMs = 0;
      _cdRunning = false;
      _cdFinished = true;
      _alarmRinging = true;
      _alarmRingStartMs = (uint32_t)millis();
      strlcpy(_alarmLabel, "TIMER DONE", sizeof(_alarmLabel));
      _pendingAlarmTrig = true;
      return true;
    } else if (diff > ALARM_LATE_WINDOW_S) {
      s_cdWakeEpoch = 0;
    }
  }

  // Check snooze first
  if (s_snoozeActive) {
    int64_t diff = nowUtc - s_snoozeEpoch;
    if (diff >= 0 && diff <= ALARM_LATE_WINDOW_S) {
      s_snoozeActive = false;
      _alarmRinging = true;
      _alarmRingStartMs = (uint32_t)millis();
      _lastAlarmTriggerMin = localEp / 60LL;
      strlcpy(_alarmLabel, s_snoozeLabel[0] ? s_snoozeLabel : "ALARM", sizeof(_alarmLabel));
      _pendingAlarmTrig = true;
      return true;
    } else if (diff > ALARM_LATE_WINDOW_S) {
      s_snoozeActive = false;
    }
  }

  // Compare against real scheduled alarms (d = 0 today, d = -1 yesterday for midnight wrap)
  if (_alarms) {
    time_t lt = (time_t)localEp;
    struct tm cur;
    gmtime_r(&lt, &cur);
    int curSecOfDay = cur.tm_hour * 3600 + cur.tm_min * 60 + cur.tm_sec;

    for (int i = 0; i < MAX_ALARMS; i++) {
      if (!_alarms[i].enabled) continue;
      int alarmSecOfDay = _alarms[i].hour24 * 3600 + _alarms[i].minute * 60;
      for (int d = 0; d >= -1; d--) {
        int wday = (cur.tm_wday + d + 7) % 7;
        bool dayOk = (_alarms[i].daysMask == 0) || ((_alarms[i].daysMask & (1 << wday)) != 0);
        if (!dayOk) continue;
        int64_t lateSec = (int64_t)(curSecOfDay - alarmSecOfDay) - (int64_t)d * 86400LL;
        if (lateSec >= 0 && lateSec <= ALARM_LATE_WINDOW_S) {
          _alarmRinging = true;
          _alarmRingStartMs = (uint32_t)millis();
          _lastAlarmTriggerMin = localEp / 60LL;
          strlcpy(_alarmLabel, _alarms[i].label[0] ? _alarms[i].label : "ALARM", sizeof(_alarmLabel));
          _pendingAlarmTrig = true;
          if (_alarms[i].daysMask == 0) {
            _alarms[i].enabled = false;
            memoryFs.saveAlarms(_alarms);
          }
          return true;
        }
      }
    }
  }

  // Not due yet: if an alarm is coming up soon (e.g. woke early due to RTC drift), sleep again!
  int64_t nextSecs = secondsUntilNextAlarm();
  if (nextSecs > 0) {
    outShouldResleep = true;
  }
  return false;
}

void RtcClock::stopAlarm() {
  _alarmRinging = false;
  _cdFinished = false;
}

void RtcClock::snoozeAlarm(uint32_t seconds) {
  _alarmRinging = false;
  _cdFinished = false;
  s_snoozeActive = true;
  s_snoozeEpoch = getNowEpoch() + (int64_t)seconds;
  strlcpy(s_snoozeLabel, _alarmLabel[0] ? _alarmLabel : "ALARM", sizeof(s_snoozeLabel));
}

void RtcClock::triggerTestAlarm() {
  _alarmRinging = true;
  _alarmRingStartMs = (uint32_t)millis();
  strlcpy(_alarmLabel, "TEST ALARM", sizeof(_alarmLabel));
  _pendingAlarmTrig = true;
}

// ---- Stopwatch ----
void RtcClock::swToggle(uint32_t nowMs) {
  uint32_t t = (nowMs != 0) ? nowMs : (uint32_t)millis();
  if (_swRunning) {
    uint32_t dt = elapsedMs(t, (uint32_t)_swLastTickMs);
    if (dt > 0) {
      _swElapsedMs += dt;
      _swLastTickMs = t;
    }
    _swRunning = false;
  } else {
    _swRunning = true;
    _swLastTickMs = t;
  }
}

void RtcClock::swLap(uint32_t nowMs) {
  if (!_swRunning) return;
  uint32_t t = (nowMs != 0) ? nowMs : (uint32_t)millis();
  uint32_t dt = elapsedMs(t, (uint32_t)_swLastTickMs);
  if (dt > 0) {
    _swElapsedMs += dt;
    _swLastTickMs = t;
  }
  uint32_t lapMs = _swElapsedMs - _swLastSplitMs;
  _swLastSplitMs = _swElapsedMs;
  _swTotalLaps++;
  _laps[_lapWriteIdx] = { _swTotalLaps, lapMs, _swElapsedMs };
  _lapWriteIdx = (_lapWriteIdx + 1) % LAP_RING_CAP;
  _pendingLapBuzz = true; // triggers single 4ms buzzer pulse!
}

void RtcClock::swReset() {
  _swRunning = false;
  _swElapsedMs = 0;
  _swLastSplitMs = 0;
  _swTotalLaps = 0;
  _lapWriteIdx = 0;
  memset(_laps, 0, sizeof(_laps));
}

String RtcClock::swLapsJson() const {
  String s = "[";
  uint32_t count = (_swTotalLaps < LAP_RING_CAP) ? _swTotalLaps : LAP_RING_CAP;
  for (uint32_t i = 0; i < count; i++) {
    // Newest first
    uint32_t idx = (_lapWriteIdx + LAP_RING_CAP - 1 - i) % LAP_RING_CAP;
    if (i > 0) s += ",";
    s += "{\"n\":" + String(_laps[idx].num) +
         ",\"lap\":" + String(_laps[idx].lapMs) +
         ",\"split\":" + String(_laps[idx].splitMs) + "}";
  }
  s += "]";
  return s;
}

// ---- Countdown ----
void RtcClock::cdSet(uint8_t h, uint8_t m, uint8_t s) {
  _cdSetH = (uint8_t)clampI(h, 0, 99);
  _cdSetM = (uint8_t)clampI(m, 0, 59);
  _cdSetS = (uint8_t)clampI(s, 0, 59);
  _cdTotalMs = ((uint32_t)_cdSetH * 3600UL + (uint32_t)_cdSetM * 60UL + (uint32_t)_cdSetS) * 1000UL;
  _cdRemainMs = _cdTotalMs;
  _cdRunning = false;
  _cdFinished = false;
}

void RtcClock::cdToggle() {
  if (_cdFinished) {
    cdReset();
    return;
  }
  if (_cdRemainMs == 0) _cdRemainMs = _cdTotalMs;
  if (_cdRemainMs == 0) return;
  _cdRunning = !_cdRunning;
  _cdLastTickMs = millis();
}

void RtcClock::cdReset() {
  _cdRunning = false;
  _cdFinished = false;
  _cdRemainMs = _cdTotalMs;
}

void RtcClock::tick10ms(unsigned long now, bool& outLapBuzzed, bool& outAlarmTriggered, bool* outAlarmAutoStopped) {
  outLapBuzzed = _pendingLapBuzz;
  _pendingLapBuzz = false;
  outAlarmTriggered = _pendingAlarmTrig;
  _pendingAlarmTrig = false;
  if (outAlarmAutoStopped) *outAlarmAutoStopped = false;

  applyPendingNtpSync();

  if (_alarmRinging && elapsedMs((uint32_t)now, _alarmRingStartMs) >= ALARM_AUTO_STOP_MS) {
    stopAlarm();
    if (outAlarmAutoStopped) *outAlarmAutoStopped = true;
  }

  if (_swRunning) {
    uint32_t dt = elapsedMs((uint32_t)now, (uint32_t)_swLastTickMs);
    if (dt > 0) {
      _swLastTickMs = now;
      _swElapsedMs += dt;
    }
  }

  if (_cdRunning) {
    uint32_t dt = elapsedMs((uint32_t)now, (uint32_t)_cdLastTickMs);
    if (dt > 0) {
      _cdLastTickMs = now;
      if (dt >= _cdRemainMs) {
        _cdRemainMs = 0;
        _cdRunning = false;
        _cdFinished = true;
        _alarmRinging = true;
        _alarmRingStartMs = (uint32_t)now;
        strlcpy(_alarmLabel, "TIMER DONE", sizeof(_alarmLabel));
        outAlarmTriggered = true;
      } else {
        _cdRemainMs -= dt;
      }
    }
  }

  static unsigned long lastAlarmCheckMs = 0;
  if (elapsedMs((uint32_t)now, (uint32_t)lastAlarmCheckMs) >= 500) {
    lastAlarmCheckMs = now;
    int32_t tz = _cfg ? _cfg->tzOffsetSec : DEFAULT_TZ_OFFSET_S;
    checkAlarms(getNowEpoch() + tz);
  }

  // Keep awake clock anchor refreshed & persisted every 10 min (before-sleep and post-sync saves cover shorter gaps)
  if (elapsedMs((uint32_t)now, (uint32_t)s_lastSaveMs) >= 600000UL) {
    s_lastSaveMs = now;
    int64_t cur = getNowEpoch();
    if (cur > 1700000000LL) {
      s_lastMonoEp = cur;
      savePersist();
    }
  }
}

void RtcClock::snapshot(ClockSnapshot& out) const {
  int32_t tz = _cfg ? _cfg->tzOffsetSec : DEFAULT_TZ_OFFSET_S;
  int64_t localEp = getNowEpoch() + tz;
  out.epoch = localEp;

  time_t lt = (time_t)localEp;
  struct tm t;
  gmtime_r(&lt, &t);

  uint8_t h24 = (uint8_t)t.tm_hour;
  out.isPm   = (h24 >= 12);
  out.hour12 = h24 % 12;
  if (out.hour12 == 0) out.hour12 = 12;
  out.minute = (uint8_t)t.tm_min;
  out.second = (uint8_t)t.tm_sec;
  out.day    = (uint8_t)t.tm_mday;
  out.month  = (uint8_t)(t.tm_mon + 1);
  out.year   = (uint16_t)(t.tm_year + 1900);
  out.wday   = (uint8_t)t.tm_wday;

  out.ntpSynced  = s_ntpSynced;
  out.timeValid  = s_timeValid;
  out.rtcScale   = (float)s_rtcScale;
  out.lastErrMs  = s_lastErrMs;
  out.syncCount  = s_syncCount;

  out.alarmRinging = _alarmRinging;
  strlcpy(out.alarmLabel, _alarmLabel, sizeof(out.alarmLabel));
  int64_t dummySecs;
  computeNextAlarm(localEp, out.hasNextAlarm, out.nextAlarmH12, out.nextAlarmMin, out.nextAlarmPm, dummySecs);

  out.swRunning   = _swRunning;
  out.swElapsedMs = _swElapsedMs;
  out.swTotalLaps = _swTotalLaps;
  if (_swTotalLaps > 0) {
    uint32_t idx = (_lapWriteIdx + LAP_RING_CAP - 1) % LAP_RING_CAP;
    out.swLastLapMs = _laps[idx].lapMs;
  } else {
    out.swLastLapMs = 0;
  }

  out.cdRunning  = _cdRunning;
  out.cdFinished = _cdFinished;
  out.cdRemainMs = _cdRemainMs;
  out.cdTotalMs  = _cdTotalMs;
  out.cdSetH     = _cdSetH;
  out.cdSetM     = _cdSetM;
  out.cdSetS     = _cdSetS;
}

void RtcClock::formatDateShort(const ClockSnapshot& c, char* out, size_t len) {
  static const char* const DAYS[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
  static const char* const MONS[] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
  const char* d = DAYS[c.wday % 7];
  const char* m = MONS[(c.month >= 1 && c.month <= 12) ? (c.month - 1) : 0];
  snprintf(out, len, "%s %02d %s", d, c.day, m);
}

void RtcClock::formatStopwatch(uint32_t ms, char* out, size_t len) {
  uint32_t totalS = ms / 1000UL;
  uint32_t tenths = (ms % 1000UL) / 100UL;
  uint32_t h = totalS / 3600UL;
  uint32_t m = (totalS % 3600UL) / 60UL;
  uint32_t s = totalS % 60UL;
  if (h > 0) snprintf(out, len, "%lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
  else       snprintf(out, len, "%02lu:%02lu.%lu", (unsigned long)m, (unsigned long)s, (unsigned long)tenths);
}

void RtcClock::formatCountdown(uint32_t ms, char* out, size_t len) {
  uint32_t totalS = (ms + 999UL) / 1000UL;
  uint32_t h = totalS / 3600UL;
  uint32_t m = (totalS % 3600UL) / 60UL;
  uint32_t s = totalS % 60UL;
  snprintf(out, len, "%02lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
}
