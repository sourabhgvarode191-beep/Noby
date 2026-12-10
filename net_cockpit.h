#pragma once

// ============================================================================
//  NobyOS 2.0 — Wi-Fi AP/STA, Captive DNS, mDNS, WebSocket, REST & Web OTA
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

class NetCockpit {
public:
  void begin(RobotConfig* cfg, QueueHandle_t cmdQueue);
  void tick(unsigned long now, const RobotSnapshot& snap);

  void getNetSummary(NetSummary& out) const;
  void reconnectSta();

private:
  struct WsSlot {
    bool active;
    uint32_t id;
  };

  RobotConfig*  _cfg = nullptr;
  QueueHandle_t _cmdQ = nullptr;
  bool          _mdnsStarted = false;
  bool          _staConnecting = false;
  unsigned long _lastTeleMs = 0;
  unsigned long _lastStaCheckMs = 0;
  uint8_t       _wsCount = 0;

  void setupRoutes();
  void sendCmd(const CommandMsg& cmd);
  void handleWsCommand(const char* json);
  void pollWebSockets(unsigned long now);
  void broadcastTelemetry(const RobotSnapshot& snap);
  String buildStatusJson(const RobotSnapshot& snap, bool compactForWs);
};

extern NetCockpit netCockpit;
