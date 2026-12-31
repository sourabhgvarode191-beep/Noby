#pragma once

// ============================================================================
//  NobyOS 3.4 — Always-On BLE Nordic UART Command Service (NUS)
//  Works simultaneously with Wi-Fi under the huge_app (3 MB) partition.
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#define BLE_NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_NUS_RX_UUID      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_NUS_TX_UUID      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

class BleCtrl {
public:
  void begin(const RobotConfig* cfg, QueueHandle_t cmdQueue);
  void tick(unsigned long now, const RobotSnapshot& snap, const NetSummary& net);
  void setEnabled(bool en);
  void shutdownForSleep();

  bool isEnabled()   const { return _enabled; }
  bool isConnected() const { return _connected; }
  void handleRx(const char* data, size_t len);
  void onConnect();
  void onDisconnect();

private:
  const RobotConfig* _cfg = nullptr;
  QueueHandle_t _cmdQ = nullptr;
  bool _initialized = false;
  bool _enabled = false;
  volatile bool _connected = false;
  volatile bool _restartAdv = false;
  unsigned long _lastNotifyMs = 0;

  char _rxBuf[160];
  size_t _rxPos = 0;
  bool _rxOverflow = false;
  uint16_t _mtu = 23;

  void sendCmd(const CommandMsg& m);
  void execLine(const char* line);
};

extern BleCtrl bleCtrl;
