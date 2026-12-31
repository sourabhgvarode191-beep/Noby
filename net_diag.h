#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Async ICMP Ping, RAM-Only History Graphs & Speed Test Engine
//  NOTE: Speed/ping history lives strictly in RAM (never saved to flash).
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

class NetDiag {
public:
  void begin(const RobotConfig* cfg);
  void startPingTask();
  void requestPingNow();
  void requestSpeedTest();
  void setPaused(bool paused) { _paused = paused; }
  void setLanSpeedResult(float downMbps, float upMbps);
  void getState(NetDiagState& out) const;
  String getHistoryJson() const;
  void resetStats();

  static bool icmpPingOnce(const char* host, uint32_t timeoutMs, float& outRttMs, char* outIp, size_t ipLen);

private:
  const RobotConfig* _cfg = nullptr;
  NetDiagState _st;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;

  volatile bool _pingNowReq = false;
  volatile bool _speedReq   = false;
  volatile bool _paused     = false;
  bool          _taskStarted = false;

  static void taskEntry(void* arg);
  void runLoop();
  void doPing();
  void doWanSpeedTest();
  void pushPingSample(float ms);
  void pushSpeedSample(float dl, float ul);
};

extern NetDiag netDiag;
