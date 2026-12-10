#pragma once

// ============================================================================
//  NobyOS 2.0 — USB Serial Command & Diagnostic Shell (115200 baud)
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

class SerialCli {
public:
  void begin(RobotConfig* cfg, QueueHandle_t cmdQueue);
  void tick(const RobotSnapshot& snap, const NetSummary& net);

private:
  RobotConfig*  _cfg  = nullptr;
  QueueHandle_t _cmdQ = nullptr;
  char          _line[128];
  uint8_t       _len = 0;

  void execLine(char* line, const RobotSnapshot& snap, const NetSummary& net);
  void sendCmd(const CommandMsg& cmd);
  void printHelp();
  void printStatus(const RobotSnapshot& snap, const NetSummary& net);
};

extern SerialCli serialCli;
