#include "serial_cli.h"
#include "memory_fs.h"
#include "cmd_codec.h"
#include "rtc_clock.h"
#include "net_diag.h"
#include <WiFi.h>
#include <string.h>
#include <stdlib.h>

SerialCli serialCli;

void SerialCli::begin(RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS], WifiProfile wifiList[], int* wifiCount, QueueHandle_t cmdQueue) {
  _cfg = cfg;
  _alarms = alarms;
  _wifiList = wifiList;
  _wifiCount = wifiCount;
  _cmdQ = cmdQueue;
  _pos = 0;
  _overflow = false;
}

void SerialCli::sendCmd(const CommandMsg& cmd) {
  if (_cmdQ) xQueueSend(_cmdQ, &cmd, 0);
}

void SerialCli::handleJsonCmd(const char* json) {
  CommandMsg m{};
  if (parseCommandJson(json, m)) sendCmd(m);
}

void SerialCli::tick(const RobotSnapshot& snap, const NetSummary& net) {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (_overflow) {
        Serial.println("@@JSON@@{\"ok\":false,\"error\":\"line too long\"}");
        _overflow = false;
        _pos = 0;
        continue;
      }
      _buf[_pos] = '\0';
      if (_pos > 0) execLine(_buf, snap, net);
      _pos = 0;
    } else if (!_overflow) {
      if (_pos + 1 < sizeof(_buf)) {
        _buf[_pos++] = c;
      } else {
        _overflow = true;
      }
    }
  }
}

void SerialCli::execLine(const char* line, const RobotSnapshot& snap, const NetSummary& net) {
  // Ultra-fast zero-reply joystick path: "d <x> <y>" (no JSON parsing, zero lag!)
  if (line[0] == 'd' && line[1] == ' ') {
    int x = 0, y = 0;
    if (sscanf(line + 2, "%d %d", &x, &y) == 2) {
      CommandMsg m{};
      if (x == 0 && y == 0) { m.type = CMD_STOP; }
      else { m.type = CMD_DRIVE; m.i1 = x; m.i2 = y; }
      sendCmd(m);
    }
    return;
  }

  if (!strcmp(line, "status")) {
    Serial.print("@@JSON@@");
    Serial.println(buildStatusJson(snap, net));
    return;
  }
  if (!strcmp(line, "get_cfg") && _cfg) {
    Serial.print("@@JSON@@");
    Serial.println(memoryFs.serializeConfigJson(*_cfg));
    return;
  }
  if (!strcmp(line, "get_pin") && _cfg) {
    Serial.printf("@@JSON@@{\"pin\":\"%s\"}\n", _cfg->authPin);
    return;
  }
  if (!strcmp(line, "get_wifi") && _wifiList && _wifiCount) {
    Serial.print("@@JSON@@");
    Serial.println(memoryFs.serializeWifiJson(_wifiList, *_wifiCount, true));
    return;
  }
  if (!strcmp(line, "get_history")) {
    Serial.print("@@JSON@@");
    Serial.println(netDiag.getHistoryJson());
    return;
  }
  if (!strcmp(line, "get_alarms") && _alarms) {
    Serial.print("@@JSON@@");
    Serial.println(memoryFs.serializeAlarmsJson(_alarms));
    return;
  }
  if (!strcmp(line, "get_laps")) {
    Serial.print("@@JSON@@");
    Serial.println(rtcClock.swLapsJson());
    return;
  }
  if (!strcmp(line, "scan")) {
    netDiag.setPaused(true);
    bool wasAp = net.apMode;
    if (wasAp) { WiFi.mode(WIFI_AP_STA); delay(60); }
    int n = WiFi.scanNetworks(false, false, false, 180);
    String j = "[";
    int out = 0;
    for (int i = 0; i < n && out < 16; i++) {
      String ss = WiFi.SSID(i);
      if (!ss.length()) continue;
      if (out > 0) j += ",";
      j += "{\"ssid\":\"" + MemoryFs::jsonEscape(ss.c_str()) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
      out++;
    }
    j += "]";
    WiFi.scanDelete();
    if (wasAp) { WiFi.mode(WIFI_AP); WiFi.setTxPower(WIFI_POWER_19_5dBm); }
    else netDiag.setPaused(false);
    Serial.print("@@JSON@@");
    Serial.println(j);
    return;
  }
  if (strncmp(line, "cmd ", 4) == 0) {
    handleJsonCmd(line + 4);
    Serial.println("@@JSON@@{\"ok\":true}");
    return;
  }
  if (strncmp(line, "set_cfg ", 8) == 0 && _cfg) {
    const char* payload = line + 8;
    if (!MemoryFs::isValidJson(payload)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"invalid json\"}");
      return;
    }
    memoryFs.lock();
    RobotConfig tmpCfg = *_cfg;
    memoryFs.applyConfigJson(String(payload), tmpCfg);
    tmpCfg.firstBootDone = true;
    bool saved = memoryFs.saveConfig(tmpCfg);
    if (saved) *_cfg = tmpCfg;
    memoryFs.unlock();
    if (!saved) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    CommandMsg m{}; m.type = CMD_APPLY_CONFIG; sendCmd(m);
    Serial.println("@@JSON@@{\"ok\":true}");
    return;
  }
  if (strncmp(line, "set_wifi ", 9) == 0 && _wifiList && _wifiCount) {
    const char* payload = line + 9;
    if (!MemoryFs::isValidJson(payload)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"invalid json\"}");
      return;
    }
    static WifiProfile tmp[MAX_WIFI_PROFILES];
    memoryFs.lock();
    int newCnt = memoryFs.applyWifiJson(String(payload), _wifiList, *_wifiCount, tmp, MAX_WIFI_PROFILES);
    bool saved = memoryFs.saveWifiList(tmp, newCnt);
    if (saved) {
      memcpy(_wifiList, tmp, sizeof(WifiProfile) * MAX_WIFI_PROFILES);
      *_wifiCount = newCnt;
    }
    memoryFs.unlock();
    if (!saved) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    Serial.println("@@JSON@@{\"ok\":true}");
    return;
  }
  if (strncmp(line, "set_alarms ", 11) == 0 && _alarms) {
    const char* payload = line + 11;
    if (!MemoryFs::isValidJson(payload)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"invalid json\"}");
      return;
    }
    AlarmItem tmpAlarms[MAX_ALARMS];
    memoryFs.lock();
    memcpy(tmpAlarms, _alarms, sizeof(tmpAlarms));
    memoryFs.applyAlarmsJson(String(payload), tmpAlarms);
    bool saved = memoryFs.saveAlarms(tmpAlarms);
    if (saved) memcpy(_alarms, tmpAlarms, sizeof(tmpAlarms));
    memoryFs.unlock();
    if (!saved) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    CommandMsg m{}; m.type = CMD_ALARM_SAVE; sendCmd(m);
    Serial.println("@@JSON@@{\"ok\":true}");
    return;
  }
  if (!strcmp(line, "rotate_sec") && _cfg) {
    memoryFs.lock();
    MemoryFs::generateRandomPin(_cfg->authPin);
    MemoryFs::generateRandomApPass(_cfg->apPass);
    bool saved = memoryFs.saveConfig(*_cfg);
    char pin[7];
    char pass[11];
    snprintf(pin, sizeof(pin), "%s", _cfg->authPin);
    snprintf(pass, sizeof(pass), "%s", _cfg->apPass);
    memoryFs.unlock();
    if (!saved) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    Serial.printf("@@JSON@@{\"ok\":true,\"authPin\":\"%s\",\"apPass\":\"%s\"}\n", pin, pass);
    return;
  }
  if (strncmp(line, "set_time ", 9) == 0) {
    rtcClock.setEpochManual(strtoll(line + 9, nullptr, 10));
    Serial.println("@@JSON@@{\"ok\":true}");
    return;
  }
  if (!strcmp(line, "ap"))      { CommandMsg m{}; m.type = CMD_FORCE_AP; sendCmd(m); Serial.println("OK AP"); return; }
  if (!strcmp(line, "connect")) { CommandMsg m{}; m.type = CMD_CONNECT_WIFI; sendCmd(m); Serial.println("OK connect"); return; }
  if (!strcmp(line, "sleep"))   { CommandMsg m{}; m.type = CMD_SLEEP_NOW; sendCmd(m); Serial.println("OK sleep"); return; }
}
