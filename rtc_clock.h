#pragma once

// ============================================================================
//  NobyOS 3.4.0 — 12h AM/PM RTC Clock, Drift-Learning AI, Alarms & Timers
// ============================================================================

#include "robot_types.h"
#include "memory_fs.h"
#include <Arduino.h>

class RtcClock {
public:
  void begin(const RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS]);
  void reloadAlarms(const AlarmItem alarms[MAX_ALARMS]);
  void tick10ms(unsigned long now, bool& outLapBuzzed, bool& outAlarmTriggered, bool* outAlarmAutoStopped = nullptr);

  // Time & Drift-AI NTP calibration
  int64_t getNowEpoch() const;
  void    setEpochManual(int64_t utcEpoch);
  bool    syncFromNtp(const char* server);
  void    onNtpSyncTime(int64_t utcEpoch, int64_t timerUs);
  void    prepareForSleep();
  void    savePersist();
  void    snapshot(ClockSnapshot& out) const;

  // Alarms & deep-sleep timer wakeup
  bool    isAlarmRinging() const { return _alarmRinging; }
  void    stopAlarm();
  void    snoozeAlarm(uint32_t seconds = 300);
  void    triggerTestAlarm();
  bool    handleTimerWake(bool& outShouldResleep);
  int64_t secondsUntilNextAlarm() const;
  uint64_t getNextAlarmWakeUs() const; // 0 if no alarm enabled

  // Stopwatch (unlimited lap counter)
  void     swToggle(uint32_t nowMs = 0);
  void     swLap(uint32_t nowMs = 0);  // adds lap + triggers 4ms buzz flag (ignored if stopped)
  void     swReset();
  bool     swIsRunning() const { return _swRunning; }
  uint32_t swElapsedMs() const { return _swElapsedMs; }
  uint32_t swTotalLaps() const { return _swTotalLaps; }
  String   swLapsJson() const;

  // Countdown HH:MM:SS
  void     cdSet(uint8_t h, uint8_t m, uint8_t s);
  void     cdToggle();
  void     cdReset();
  bool     cdIsRunning() const { return _cdRunning; }
  bool     cdIsFinished() const { return _cdFinished; }

  // 12-hour formatting helpers
  static void formatDateShort(const ClockSnapshot& c, char* out, size_t len);
  static void formatStopwatch(uint32_t ms, char* out, size_t len);
  static void formatCountdown(uint32_t ms, char* out, size_t len);

  static const uint32_t LAP_RING_CAP = MAX_LAP_HISTORY;

private:
  struct LapRec {
    uint32_t num;
    uint32_t lapMs;
    uint32_t splitMs;
  };

  const RobotConfig* _cfg = nullptr;
  AlarmItem* _alarms = nullptr;  // Points directly to single source of truth (gAlarms)

  bool     _alarmRinging = false;
  char     _alarmLabel[16] = {0};
  int64_t  _lastAlarmTriggerMin = -1;
  uint32_t _alarmRingStartMs = 0;

  // Stopwatch
  bool          _swRunning = false;
  unsigned long _swLastTickMs = 0;
  uint32_t      _swElapsedMs = 0;
  uint32_t      _swLastSplitMs = 0;
  uint32_t      _swTotalLaps = 0;
  LapRec        _laps[LAP_RING_CAP];
  uint32_t      _lapWriteIdx = 0;

  // Countdown
  bool          _cdRunning = false;
  bool          _cdFinished = false;
  uint8_t       _cdSetH = 0, _cdSetM = 5, _cdSetS = 0;
  uint32_t      _cdTotalMs = 300000UL;
  uint32_t      _cdRemainMs = 300000UL;
  unsigned long _cdLastTickMs = 0;

  // Pending event flags for Core 1
  bool _pendingLapBuzz = false;
  bool _pendingAlarmTrig = false;

  void checkAlarms(int64_t localEpoch);
  void applyPendingNtpSync();
  void computeNextAlarm(int64_t localEpoch, bool& found, uint8_t& h12, uint8_t& min, bool& pm, int64_t& secsOut) const;
  int64_t sysNowUs() const;
  int64_t timerNowUs() const;
};

extern RtcClock rtcClock;
