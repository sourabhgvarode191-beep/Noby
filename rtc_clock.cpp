#include "rtc_clock.h"
#include <sys/time.h>
#include <time.h>
#include <WiFi.h>
#include <string.h>
#include <math.h>

RtcClock rtcClock;

// ---- Survives ESP32 Deep Sleep (RTC Slow Memory) ----
#define RTC_STATE_MAGIC 0x4E423331UL  // "NB31"
RTC_DATA_ATTR static uint32_t s_rtcMagic     = 0;
RTC_DATA_ATTR static bool     s_hasAnchor    = false;
RTC_DATA_ATTR static int64_t  s_anchorEpoch  = 0;     // UTC epoch at anchor
RTC_DATA_ATTR static int64_t  s_anchorSysUs  = 0;     // raw gettimeofday() us at anchor
RTC_DATA_ATTR static int64_t  s_lastNtpEpoch = 0;     // pure NTP epoch for drift math
RTC_DATA_ATTR static int64_t  s_lastMonoEp   = 0;     // strictly monotonic guard
RTC_DATA_ATTR static double   s_rtcScale     = 1.0;   // learned drift multiplier
RTC_DATA_ATTR static uint32_t s_syncCount    = 0;
RTC_DATA_ATTR static int32_t  s_lastErrMs    = 0;
RTC_DATA_ATTR static bool     s_ntpSynced    = false;
RTC_DATA_ATTR static bool     s_snoozeActive = false;
RTC_DATA_ATTR static int64_t  s_snoozeEpoch  = 0;
RTC_DATA_ATTR static char     s_snoozeLabel[16] = {0};

static const uint32_t ALARM_AUTO_STOP_MS  = 60000UL;
static const int64_t  ALARM_LATE_WINDOW_S = 180LL;

static unsigned long s_awakeAnchorMs = 0;
static int64_t       s_awakeAnchorEp = 0;
static unsigned long s_lastSaveMs    = 0;

int64_t RtcClock::sysNowUs() const {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000000LL + (int64_t)tv.tv_usec;
}

void RtcClock::begin(const RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS]) {
  _cfg = cfg;
  _alarms = alarms;

  if (s_rtcMagic != RTC_STATE_MAGIC) {
    // Cold boot / battery drop — restore learned drift & last saved clock from LittleFS
    s_rtcMagic     = RTC_STATE_MAGIC;
    s_hasAnchor    = false;
    s_anchorEpoch  = 0;
    s_anchorSysUs  = 0;
    s_lastNtpEpoch = 0;
    s_lastMonoEp   = 0;
    s_rtcScale     = 1.0;
    s_syncCount    = 0;
    s_lastErrMs    = 0;
    s_ntpSynced    = false;
    s_snoozeActive = false;
    s_snoozeEpoch  = 0;
    s_snoozeLabel[0] = '\0';

    ClockPersist cp;
    if (memoryFs.loadClockPersist(cp)) {
      s_rtcScale     = cp.rtcScale;
      s_syncCount    = cp.syncCount;
      s_lastErrMs    = cp.lastErrMs;
      s_lastNtpEpoch = cp.lastNtpEpoch;
      int64_t bestEp = (cp.lastSavedEpoch > cp.lastNtpEpoch) ? cp.lastSavedEpoch : cp.lastNtpEpoch;
      if (bestEp > 1700000000LL) {
        s_anchorEpoch = bestEp;
        s_anchorSysUs = sysNowUs();
        s_lastMonoEp  = bestEp;
        s_hasAnchor   = true;
      }
    }
  }
  s_awakeAnchorMs = millis();
  s_awakeAnchorEp = getNowEpoch();
  s_lastSaveMs    = millis();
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
    int64_t ep = (int64_t)tv.tv_sec;
    if (s_awakeAnchorEp > 0) {
      int64_t byMillis = s_awakeAnchorEp + (int64_t)(elapsedMs((uint32_t)millis(), (uint32_t)s_awakeAnchorMs) / 1000UL);
      if (byMillis > ep) return byMillis;
    }
    return ep;
  }
  int64_t rawUs = sysNowUs() - s_anchorSysUs;
  int64_t byRtc = s_anchorEpoch;
  if (rawUs > 0) {
    double corrSec = ((double)rawUs / 1000000.0) * s_rtcScale;
    byRtc = s_anchorEpoch + (int64_t)llround(corrSec);
  }
  // Never freeze while awake even if gettimeofday() briefly jumps during Wi-Fi/SNTP!
  int64_t byMillis = s_awakeAnchorEp + (int64_t)(elapsedMs((uint32_t)millis(), (uint32_t)s_awakeAnchorMs) / 1000UL);
  int64_t best = (byRtc >= byMillis) ? byRtc : byMillis;
  if (best < s_lastMonoEp) best = s_lastMonoEp;
  return best;
}

void RtcClock::setEpochManual(int64_t utcEpoch) {
  if (utcEpoch < 1700000000LL) return;
  s_anchorEpoch   = utcEpoch;
  s_anchorSysUs   = sysNowUs();
  s_lastMonoEp    = utcEpoch;
  s_hasAnchor     = true;
  s_awakeAnchorMs = millis();
  s_awakeAnchorEp = utcEpoch;
  struct timeval tv = { (time_t)utcEpoch, 0 };
  settimeofday(&tv, nullptr);
  savePersist();
}

bool RtcClock::syncFromNtp(const char* server) {
  if (WiFi.status() != WL_CONNECTED) return false;
  const char* srv = (server && server[0]) ? server : DEFAULT_NTP_SERVER;

  // Snapshot our current RTC prediction BEFORE configTime() modifies gettimeofday()!
  int64_t predBefore = getNowEpoch();
  int64_t preUs      = sysNowUs();
  bool hadAnchor     = s_hasAnchor && s_ntpSynced;

  configTime(0, 0, srv, DEFAULT_NTP_FALLBACK);

  struct tm tinfo;
  bool got = false;
  for (int i = 0; i < 20; i++) {
    if (getLocalTime(&tinfo, 250)) {
      time_t nowSec = time(nullptr);
      if (nowSec > 1700000000) {
        int64_t ntpEpoch = (int64_t)nowSec;
        int64_t nowUs    = sysNowUs();

        if (hadAnchor && s_lastNtpEpoch > 1700000000LL) {
          double rawElapsedSec  = (double)(preUs - s_anchorSysUs) / 1000000.0;
          double realElapsedSec = (double)(ntpEpoch - s_lastNtpEpoch);
          s_lastErrMs = (int32_t)llround(((double)predBefore - (double)ntpEpoch) * 1000.0);

          if (rawElapsedSec >= 30.0 && realElapsedSec >= 30.0) {
            double measuredScale = realElapsedSec / rawElapsedSec;
            if (measuredScale > 0.90 && measuredScale < 1.10) {
              double alpha = (s_syncCount < 4) ? 0.35 : 0.20;
              s_rtcScale = s_rtcScale * (1.0 - alpha) + measuredScale * alpha;
            }
          }
        }

        s_anchorEpoch   = ntpEpoch;
        s_lastNtpEpoch  = ntpEpoch;
        s_anchorSysUs   = nowUs;
        s_lastMonoEp    = ntpEpoch;
        s_awakeAnchorMs = millis();
        s_awakeAnchorEp = ntpEpoch;
        s_hasAnchor     = true;
        s_ntpSynced     = true;
        s_syncCount++;

        savePersist();
        got = true;
        break;
      }
    }
    delay(120);
  }
  return got;
}

void RtcClock::savePersist() {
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
void RtcClock::swToggle() {
  if (_swRunning) {
    _swRunning = false;
  } else {
    _swRunning = true;
    _swLastTickMs = millis();
  }
}

void RtcClock::swLap() {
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

  // Keep awake clock anchor refreshed & persisted every 30s so power drops never lose minutes
  if (elapsedMs((uint32_t)now, (uint32_t)s_lastSaveMs) >= 30000UL) {
    s_lastSaveMs = now;
    int64_t cur = getNowEpoch();
    if (cur > 1700000000LL) {
      s_lastMonoEp = cur;
      s_awakeAnchorEp = cur;
      s_awakeAnchorMs = now;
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
