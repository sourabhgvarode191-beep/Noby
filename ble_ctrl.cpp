#include "ble_ctrl.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#include <esp_bt.h>
#include <string.h>
#include <stdlib.h>

BleCtrl bleCtrl;

static BLEServer*         gBleServer = nullptr;
static BLECharacteristic* gTxChar    = nullptr;
static BLECharacteristic* gRxChar    = nullptr;

class NobyServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    (void)s;
    bleCtrl.onConnect();
  }
  void onDisconnect(BLEServer* s) override {
    (void)s;
    bleCtrl.onDisconnect();
  }
};

class NobyRxCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    String val = c->getValue();
    if (val.length() > 0) {
      bleCtrl.handleRx(val.c_str(), val.length());
    }
  }
};

static bool bKeyPos(const char* s, const char* key, const char*& val) {
  char pat[24];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(s, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == ':') p++;
  val = p;
  return *p != '\0';
}

static bool bGetStr(const char* s, const char* key, char* out, size_t len) {
  const char* p = nullptr;
  if (!bKeyPos(s, key, p) || *p != '"') return false;
  p++;
  size_t w = 0;
  while (*p && *p != '"' && w + 1 < len) {
    if (*p == '\\' && *(p + 1)) p++;
    out[w++] = *p++;
  }
  out[w] = '\0';
  return true;
}

static int bGetInt(const char* s, const char* key, int defVal) {
  const char* p = nullptr;
  if (!bKeyPos(s, key, p)) return defVal;
  return atoi(p);
}

void BleCtrl::begin(const RobotConfig* cfg, QueueHandle_t cmdQueue) {
  _cfg = cfg;
  _cmdQ = cmdQueue;
  _rxPos = 0;
  _enabled = _cfg ? _cfg->bleEnabled : true;
  if (_enabled) {
    setEnabled(true);
  }
}

void BleCtrl::setEnabled(bool en) {
  _enabled = en;
  if (en) {
    if (!_initialized) {
      // Release unused Classic BT RAM (~35-45 KB) so BLE + Wi-Fi have healthy headroom!
      esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
      const char* name = (_cfg && _cfg->robotName[0]) ? _cfg->robotName : DEFAULT_ROBOT_NAME;
      BLEDevice::init(name);

      // Require authenticated MITM pairing using the per-device 6-digit PIN
      uint32_t pinNum = (_cfg && _cfg->authPin[0]) ? (uint32_t)strtoul(_cfg->authPin, nullptr, 10) : 0;
      BLESecurity::setAuthenticationMode(true, true, true);
      BLESecurity::setCapability(ESP_IO_CAP_OUT);
      BLESecurity::setPassKey(true, pinNum);
      BLESecurity::setForceAuthentication(true);

      gBleServer = BLEDevice::createServer();
      gBleServer->setCallbacks(new NobyServerCb());

      BLEService* svc = gBleServer->createService(BLE_NUS_SERVICE_UUID);
      gTxChar = svc->createCharacteristic(BLE_NUS_TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
      gTxChar->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
      BLE2902* cccd = new BLE2902();
      cccd->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM | ESP_GATT_PERM_WRITE_ENC_MITM);
      gTxChar->addDescriptor(cccd);

      gRxChar = svc->createCharacteristic(
        BLE_NUS_RX_UUID,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
      );
      gRxChar->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
      gRxChar->setCallbacks(new NobyRxCb());
      svc->start();

      BLEAdvertising* adv = BLEDevice::getAdvertising();
      adv->addServiceUUID(BLE_NUS_SERVICE_UUID);
      adv->setScanResponse(true);
      adv->setMinPreferred(0x06);
      adv->setMaxPreferred(0x12);
      _initialized = true;
    }
    BLEDevice::startAdvertising();
    Serial.println("[BLE] Always-on BLE NUS advertising as 'Noby'");
  } else {
    _restartAdv = false;
    if (_initialized) {
      BLEDevice::getAdvertising()->stop();
      if (_connected && gBleServer) {
        gBleServer->disconnect(gBleServer->getConnId());
      }
      Serial.println("[BLE] Disabled (advertising stopped, client disconnected)");
    }
  }
}

void BleCtrl::shutdownForSleep() {
  _restartAdv = false;
  if (_initialized) {
    BLEDevice::getAdvertising()->stop();
    if (_connected && gBleServer) {
      gBleServer->disconnect(gBleServer->getConnId());
    }
  }
}

void BleCtrl::onConnect() {
  _connected = true;
  Serial.println("[BLE] Client connected");
}

void BleCtrl::onDisconnect() {
  _connected = false;
  _restartAdv = _enabled;
  Serial.println("[BLE] Client disconnected");
}

void BleCtrl::sendCmd(const CommandMsg& m) {
  if (_cmdQ) xQueueSend(_cmdQ, &m, 0);
}

void BleCtrl::handleRx(const char* data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    char ch = data[i];
    if (ch == '\r') continue;
    if (ch == '\n') {
      if (!_rxOverflow) {
        _rxBuf[_rxPos] = '\0';
        if (_rxPos > 0) execLine(_rxBuf);
      }
      _rxPos = 0;
      _rxOverflow = false;
    } else if (_rxPos + 1 < sizeof(_rxBuf)) {
      if (!_rxOverflow) _rxBuf[_rxPos++] = ch;
    } else {
      // Overflow without newline: discard the whole partial command cleanly.
      _rxOverflow = true;
    }
  }
  if (_rxOverflow) {
    _rxPos = 0;
    _rxOverflow = false;
    return;
  }
  // Support single-write commands without trailing newline (nRF Connect / Web BLE).
  // A single '{' object is only executed once its closing '}' has arrived.
  if (_rxPos > 0) {
    _rxBuf[_rxPos] = '\0';
    if (_rxBuf[0] == '{') {
      if (_rxBuf[_rxPos - 1] == '}') {
        execLine(_rxBuf);
        _rxPos = 0;
      }
    } else {
      execLine(_rxBuf);
      _rxPos = 0;
    }
  }
}

void BleCtrl::execLine(const char* line) {
  CommandMsg m{};
  // Fast drive: "d <x> <y>"
  if (line[0] == 'd' && line[1] == ' ') {
    int x = 0, y = 0;
    if (sscanf(line + 2, "%d %d", &x, &y) == 2) {
      m.type = (x == 0 && y == 0) ? CMD_STOP : CMD_DRIVE;
      m.i1 = x; m.i2 = y;
      sendCmd(m);
    }
    return;
  }
  // JSON command: {"c":"..."}
  if (line[0] == '{') {
    char c[20] = {0};
    if (!bGetStr(line, "c", c, sizeof(c))) return;
    if      (!strcmp(c, "drive"))     { m.type = CMD_DRIVE; m.i1 = bGetInt(line, "x", 0); m.i2 = bGetInt(line, "y", 0); }
    else if (!strcmp(c, "stop"))      { m.type = CMD_STOP; }
    else if (!strcmp(c, "happy"))     { m.type = CMD_HAPPY; }
    else if (!strcmp(c, "face"))      { m.type = CMD_SET_FACE; m.i1 = bGetInt(line, "v", 0); m.i2 = bGetInt(line, "ms", 2400); }
    else if (!strcmp(c, "say"))       { m.type = CMD_SAY; bGetStr(line, "t", m.text, sizeof(m.text)); }
    else if (!strcmp(c, "page"))      { m.type = CMD_SET_PAGE; m.i1 = bGetInt(line, "v", 0); }
    else if (!strcmp(c, "sw_tog"))    { m.type = CMD_SW_TOGGLE; }
    else if (!strcmp(c, "sw_lap"))    { m.type = CMD_SW_LAP; }
    else if (!strcmp(c, "sw_rst"))    { m.type = CMD_SW_RESET; }
    else if (!strcmp(c, "cd_set"))    { m.type = CMD_CD_SET; m.i1 = bGetInt(line, "h", 0); m.i2 = bGetInt(line, "m", 0); m.f1 = (float)bGetInt(line, "s", 0); }
    else if (!strcmp(c, "cd_tog"))    { m.type = CMD_CD_TOGGLE; }
    else if (!strcmp(c, "cd_rst"))    { m.type = CMD_CD_RESET; }
    else if (!strcmp(c, "alarmstop")) { m.type = CMD_ALARM_STOP; }
    else if (!strcmp(c, "alarmtest")) { m.type = CMD_ALARM_TEST; }
    else if (!strcmp(c, "ap"))        { m.type = CMD_FORCE_AP; }
    else if (!strcmp(c, "connect"))   { m.type = CMD_CONNECT_WIFI; }
    else if (!strcmp(c, "sleep"))     { m.type = CMD_SLEEP_NOW; }
    else return;
    sendCmd(m);
    return;
  }
  // Plain text shortcuts (easy in Serial Bluetooth Terminal / nRF Connect)
  if      (!strcmp(line, "stop"))       { m.type = CMD_STOP; }
  else if (!strcmp(line, "happy"))      { m.type = CMD_HAPPY; }
  else if (!strcmp(line, "giggle"))     { m.type = CMD_SET_FACE; m.i1 = FACE_GIGGLE; m.i2 = 2400; }
  else if (!strcmp(line, "love"))       { m.type = CMD_SET_FACE; m.i1 = FACE_LOVE;   m.i2 = 2400; }
  else if (!strcmp(line, "wink"))       { m.type = CMD_SET_FACE; m.i1 = FACE_WINK;   m.i2 = 2400; }
  else if (!strcmp(line, "sw go"))      { m.type = CMD_SW_TOGGLE; }
  else if (!strcmp(line, "sw lap"))     { m.type = CMD_SW_LAP; }
  else if (!strcmp(line, "sw rst"))     { m.type = CMD_SW_RESET; }
  else if (!strcmp(line, "cd go"))      { m.type = CMD_CD_TOGGLE; }
  else if (!strcmp(line, "cd rst"))     { m.type = CMD_CD_RESET; }
  else if (!strcmp(line, "alarm stop")) { m.type = CMD_ALARM_STOP; }
  else if (!strcmp(line, "alarm test")) { m.type = CMD_ALARM_TEST; }
  else if (!strcmp(line, "ap"))         { m.type = CMD_FORCE_AP; }
  else if (!strcmp(line, "connect"))    { m.type = CMD_CONNECT_WIFI; }
  else if (!strcmp(line, "sleep"))      { m.type = CMD_SLEEP_NOW; }
  else if (strncmp(line, "say ", 4) == 0) {
    m.type = CMD_SAY;
    strlcpy(m.text, line + 4, sizeof(m.text));
  } else if (strncmp(line, "cd ", 3) == 0) {
    int h = 0, mm = 0, s = 0;
    if (sscanf(line + 3, "%d %d %d", &h, &mm, &s) == 3) {
      m.type = CMD_CD_SET; m.i1 = h; m.i2 = mm; m.f1 = (float)s;
    } else return;
  } else {
    return;
  }
  sendCmd(m);
}

void BleCtrl::tick(unsigned long now, const RobotSnapshot& snap, const NetSummary& net) {
  if (_restartAdv) {
    _restartAdv = false;
    delay(80);
    if (_enabled && _initialized) {
      BLEDevice::startAdvertising();
      Serial.println("[BLE] Re-advertising...");
    }
  }
  if (!_connected || !gTxChar || (elapsedMs((uint32_t)now, (uint32_t)_lastNotifyMs) < 900UL)) return;
  _lastNotifyMs = now;
  char buf[192];
  const ClockSnapshot& c = snap.clk;
  snprintf(buf, sizeof(buf),
    "{\"t\":\"%d:%02d%s\",\"ip\":\"%s\",\"p\":%.0f,\"dl\":%.2f,\"ul\":%.2f,\"sw\":%lu,\"cd\":%lu}\n",
    c.hour12, c.minute, c.isPm ? "PM" : "AM",
    net.staConnected ? net.staIp : (net.apMode ? net.apIp : ""),
    net.pingOk ? net.lastPingMs : -1.0f,
    net.downMbps, net.upMbps,
    (unsigned long)c.swElapsedMs, (unsigned long)c.cdRemainMs
  );
  if (gBleServer) {
    uint16_t mtu = gBleServer->getPeerMTU(gBleServer->getConnId());
    _mtu = (mtu < 23) ? 23 : mtu;
  }
  size_t chunkSize = (size_t)_mtu - 3;
  if (chunkSize > 180) chunkSize = 180;
  size_t total = strlen(buf);
  for (size_t off = 0; off < total; off += chunkSize) {
    size_t n = total - off;
    if (n > chunkSize) n = chunkSize;
    gTxChar->setValue((uint8_t*)buf + off, n);
    gTxChar->notify();
  }
}
