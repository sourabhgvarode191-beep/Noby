#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Multi-Wi-Fi Fallback, Low-Latency WS :81, History & REST API
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

class NetCockpit {
public:
  void begin(RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS], WifiProfile wifiList[], int* wifiCount, QueueHandle_t cmdQueue, bool startInApMode);
  void tick(unsigned long now, const RobotSnapshot& snap);

  void enterSetupApMode();
  void connectBestSavedWifi();
  void shutdownWifiForSleep();

  void getNetSummary(NetSummary& out) const;
  bool isApMode() const { return _apMode; }
  uint32_t getLastHttpActivityMs() const { return _lastHttpActivityMs; }
  uint8_t  getWsClientCount() const { return _wsCount; }

private:
  RobotConfig*  _cfg = nullptr;
  AlarmItem*    _alarms = nullptr;
  WifiProfile*  _wifiList = nullptr;
  int*          _wifiCount = nullptr;
  QueueHandle_t _cmdQ = nullptr;

  bool          _apMode = false;
  bool          _mdnsStarted = false;
  bool          _staConnecting = false;
  bool          _dnsStarted = false;
  bool          _ntpSyncedThisConn = false;

  // Ordered candidate queue (strongest RSSI first, then remaining hidden profiles)
  int           _candOrder[MAX_WIFI_PROFILES];
  int           _candCount = 0;
  int           _candIdx = 0;

  unsigned long _staAttemptStartMs = 0;
  unsigned long _lastTeleMs = 0;
  unsigned long _lastStaCheckMs = 0;
  uint32_t      _lastHttpActivityMs = 0;
  uint8_t       _wsCount = 0;
  char          _curSsid[33] = {0};

  void setupRoutes();
  void startCandidate(int pos);
  void sendCmd(const CommandMsg& cmd);
  void handleWsCommand(const char* json, int clientIdx = -1);
  bool checkPin(const char* supplied);
  bool isAuthorizedHttp();
  void pollWebSockets();
  void broadcastTelemetry(const RobotSnapshot& snap);
  String buildStatusJson(const RobotSnapshot& snap);
  void touchActivity() { _lastHttpActivityMs = millis(); }

  bool     _wsAuthed[MAX_WS_CLIENTS] = {};
  uint8_t  _wsAuthFails[MAX_WS_CLIENTS] = {};
  uint8_t  _authFailCount = 0;
  uint32_t _authLockUntilMs = 0;
};

extern NetCockpit netCockpit;
