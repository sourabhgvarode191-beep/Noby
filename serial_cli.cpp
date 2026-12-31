#include "serial_cli.h"
#include "memory_fs.h"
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

static bool scKeyPos(const char* s, const char* key, const char*& val) {
  char pat[24];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(s, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == ':') p++;
  val = p;
  return *p != '\0';
}

static bool scGetStr(const char* s, const char* key, char* out, size_t len) {
  const char* p = nullptr;
  if (!scKeyPos(s, key, p) || *p != '"') return false;
  p++;
  size_t w = 0;
  while (*p && *p != '"' && w + 1 < len) {
    if (*p == '\\' && *(p + 1)) p++;
    out[w++] = *p++;
  }
  out[w] = '\0';
  return true;
}

static int scGetInt(const char* s, const char* key, int defVal) {
  const char* p = nullptr;
  if (!scKeyPos(s, key, p)) return defVal;
  return atoi(p);
}

void SerialCli::handleJsonCmd(const char* json) {
  char c[20] = {0};
  if (!scGetStr(json, "c", c, sizeof(c))) return;
  CommandMsg m{};
  if      (!strcmp(c, "drive"))     { m.type = CMD_DRIVE; m.i1 = scGetInt(json, "x", 0); m.i2 = scGetInt(json, "y", 0); }
  else if (!strcmp(c, "stop"))      { m.type = CMD_STOP; }
  else if (!strcmp(c, "happy"))     { m.type = CMD_HAPPY; }
  else if (!strcmp(c, "face"))      { m.type = CMD_SET_FACE; m.i1 = scGetInt(json, "v", 0); m.i2 = scGetInt(json, "ms", 2400); }
  else if (!strcmp(c, "say"))       { m.type = CMD_SAY; scGetStr(json, "t", m.text, sizeof(m.text)); }
  else if (!strcmp(c, "page"))      { m.type = CMD_SET_PAGE; m.i1 = scGetInt(json, "v", 0); }
  else if (!strcmp(c, "sw_tog"))    { m.type = CMD_SW_TOGGLE; }
  else if (!strcmp(c, "sw_lap"))    { m.type = CMD_SW_LAP; }
  else if (!strcmp(c, "sw_rst"))    { m.type = CMD_SW_RESET; }
  else if (!strcmp(c, "cd_set"))    { m.type = CMD_CD_SET; m.i1 = scGetInt(json, "h", 0); m.i2 = scGetInt(json, "m", 0); m.f1 = (float)scGetInt(json, "s", 0); }
  else if (!strcmp(c, "cd_tog"))    { m.type = CMD_CD_TOGGLE; }
  else if (!strcmp(c, "cd_rst"))    { m.type = CMD_CD_RESET; }
  else if (!strcmp(c, "alarmstop")) { m.type = CMD_ALARM_STOP; }
  else if (!strcmp(c, "alarmtest")) { m.type = CMD_ALARM_TEST; }
  else if (!strcmp(c, "ap"))        { m.type = CMD_FORCE_AP; }
  else if (!strcmp(c, "connect"))   { m.type = CMD_CONNECT_WIFI; }
  else if (!strcmp(c, "sleep"))     { m.type = CMD_SLEEP_NOW; }
  else if (!strcmp(c, "cal"))       { m.type = CMD_CALIBRATE_TOUCH; }
  else if (!strcmp(c, "ntp"))       { m.type = CMD_SYNC_NTP; }
  else if (!strcmp(c, "ping"))      { m.type = CMD_PING_NOW; }
  else if (!strcmp(c, "speedwan"))  { m.type = CMD_SPEEDTEST_WAN; }
  else return;
  sendCmd(m);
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
    const ClockSnapshot& c = snap.clk;
    String escSsid = MemoryFs::jsonEscape(net.ssid);
    String escSpSt = MemoryFs::jsonEscape(net.speedStatus);
    String escWk   = MemoryFs::jsonEscape(wakeReasonToName(snap.wakeReason));
    Serial.printf("@@JSON@@{\"h12\":%u,\"min\":%u,\"sec\":%u,\"pm\":%u,\"day\":%u,\"mon\":%u,\"yr\":%u,\"wd\":%u,"
                  "\"ntp\":%u,\"rs\":%.6f,\"err\":%ld,\"sc\":%lu,"
                  "\"swRun\":%u,\"swMs\":%lu,\"swLaps\":%lu,"
                  "\"cdRun\":%u,\"cdMs\":%lu,\"cdTot\":%lu,"
                  "\"cpu\":%u,\"heap\":%lu,\"slpR\":%u,\"wk\":\"%s\","
                  "\"ap\":%u,\"sta\":%u,\"rssi\":%d,\"ssid\":\"%s\",\"ip\":\"%s\","
                  "\"pOk\":%u,\"pMs\":%.1f,\"pAvg\":%.1f,\"pLoss\":%u,"
                  "\"dl\":%.2f,\"ul\":%.2f,\"spSt\":\"%s\","
                  "\"lCmd\":%d,\"rCmd\":%d,\"roam\":%u,\"rmToday\":%u,\"rmMax\":%u,\"ble\":%u,\"bleC\":%u,"
                  "\"ta\":[%u,%u,%u,%u],\"tr\":[%u,%u,%u,%u],\"tb\":[%u,%u,%u,%u]}\n",
      c.hour12, c.minute, c.second, c.isPm ? 1 : 0, c.day, c.month, c.year, c.wday,
      c.ntpSynced ? 1 : 0, c.rtcScale, (long)c.lastErrMs, (unsigned long)c.syncCount,
      c.swRunning ? 1 : 0, (unsigned long)c.swElapsedMs, (unsigned long)c.swTotalLaps,
      c.cdRunning ? 1 : 0, (unsigned long)c.cdRemainMs, (unsigned long)c.cdTotalMs,
      snap.cpuMhz, (unsigned long)snap.freeHeap, snap.sleepIdleRemainS, escWk.c_str(),
      net.apMode ? 1 : 0, net.staConnected ? 1 : 0, (int)net.rssi, escSsid.c_str(),
      net.staConnected ? net.staIp : net.apIp,
      net.pingOk ? 1 : 0, net.lastPingMs, net.avgPingMs, net.lossPct,
      net.downMbps, net.upMbps, escSpSt.c_str(),
      (int)snap.leftCmd, (int)snap.rightCmd, snap.autoRoamEnabled ? 1 : 0,
      snap.roamMovesToday, snap.roamMaxMovesDay, snap.bleEnabled ? 1 : 0, snap.bleConnected ? 1 : 0,
      snap.touchActive[0]?1:0, snap.touchActive[1]?1:0, snap.touchActive[2]?1:0, snap.touchActive[3]?1:0,
      snap.touchRaw[0], snap.touchRaw[1], snap.touchRaw[2], snap.touchRaw[3],
      snap.touchBase[0], snap.touchBase[1], snap.touchBase[2], snap.touchBase[3]
    );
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
    RobotConfig tmpCfg = *_cfg;
    memoryFs.applyConfigJson(String(payload), tmpCfg);
    tmpCfg.firstBootDone = true;
    if (!memoryFs.saveConfig(tmpCfg)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    *_cfg = tmpCfg;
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
    int newCnt = memoryFs.applyWifiJson(String(payload), _wifiList, *_wifiCount, tmp, MAX_WIFI_PROFILES);
    if (!memoryFs.saveWifiList(tmp, newCnt)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    memcpy(_wifiList, tmp, sizeof(WifiProfile) * MAX_WIFI_PROFILES);
    *_wifiCount = newCnt;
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
    memcpy(tmpAlarms, _alarms, sizeof(tmpAlarms));
    memoryFs.applyAlarmsJson(String(payload), tmpAlarms);
    if (!memoryFs.saveAlarms(tmpAlarms)) {
      Serial.println("@@JSON@@{\"ok\":false,\"error\":\"save failed\"}");
      return;
    }
    memcpy(_alarms, tmpAlarms, sizeof(tmpAlarms));
    CommandMsg m{}; m.type = CMD_ALARM_SAVE; sendCmd(m);
    Serial.println("@@JSON@@{\"ok\":true}");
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
