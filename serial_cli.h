#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Fast Non-Blocking USB Serial Bridge (Runs on Core 1!)
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

class SerialCli {
public:
  void begin(RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS], WifiProfile wifiList[], int* wifiCount, QueueHandle_t cmdQueue);
  void tick(const RobotSnapshot& snap, const NetSummary& net);

private:
  RobotConfig*  _cfg = nullptr;
  AlarmItem*    _alarms = nullptr;
  WifiProfile*  _wifiList = nullptr;
  int*          _wifiCount = nullptr;
  QueueHandle_t _cmdQ = nullptr;
  char _buf[4096];
  size_t _pos = 0;
  bool _overflow = false;

  void execLine(const char* line, const RobotSnapshot& snap, const NetSummary& net);
  void sendCmd(const CommandMsg& cmd);
  void handleJsonCmd(const char* json);
};

extern SerialCli serialCli;
