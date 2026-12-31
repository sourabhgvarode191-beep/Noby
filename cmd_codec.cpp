#include "cmd_codec.h"
#include "memory_fs.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>

namespace {

bool keyPos(const char* s, const char* key, const char*& val) {
  char pat[24];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(s, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == ':') p++;
  val = p;
  return *p != '\0';
}

bool getStr(const char* s, const char* key, char* out, size_t len) {
  const char* p = nullptr;
  if (!keyPos(s, key, p) || *p != '"') return false;
  p++;
  size_t w = 0;
  while (*p && *p != '"' && w + 1 < len) {
    if (*p == '\\' && *(p + 1)) p++;
    out[w++] = *p++;
  }
  out[w] = '\0';
  return true;
}

int getInt(const char* s, const char* key, int defVal) {
  const char* p = nullptr;
  if (!keyPos(s, key, p)) return defVal;
  return atoi(p);
}

void appendf(String& out, const char* fmt, ...) {
  char tmp[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
  va_end(ap);
  if (n > 0) {
    if ((size_t)n < sizeof(tmp)) {
      out += tmp;
    } else {
      // Very long escaped value: build dynamically so nothing truncates.
      char* dyn = (char*)malloc((size_t)n + 1);
      if (dyn) {
        va_list ap2;
        va_start(ap2, fmt);
        vsnprintf(dyn, (size_t)n + 1, fmt, ap2);
        va_end(ap2);
        out += dyn;
        free(dyn);
      }
    }
  }
}

} // namespace

bool parseCommandJson(const char* json, CommandMsg& out) {
  if (!json) return false;
  char c[20] = {0};
  if (!getStr(json, "c", c, sizeof(c))) return false;

  CommandMsg m{};
  if      (!strcmp(c, "drive"))     { m.type = CMD_DRIVE; m.i1 = getInt(json, "x", 0); m.i2 = getInt(json, "y", 0); }
  else if (!strcmp(c, "stop"))      { m.type = CMD_STOP; }
  else if (!strcmp(c, "happy"))     { m.type = CMD_HAPPY; }
  else if (!strcmp(c, "face"))      { m.type = CMD_SET_FACE; m.i1 = getInt(json, "v", 0); m.i2 = getInt(json, "ms", 2400); }
  else if (!strcmp(c, "say"))       { m.type = CMD_SAY; getStr(json, "t", m.text, sizeof(m.text)); }
  else if (!strcmp(c, "page"))      { m.type = CMD_SET_PAGE; m.i1 = getInt(json, "v", 0); }
  else if (!strcmp(c, "sw_tog"))    { m.type = CMD_SW_TOGGLE; }
  else if (!strcmp(c, "sw_lap"))    { m.type = CMD_SW_LAP; }
  else if (!strcmp(c, "sw_rst"))    { m.type = CMD_SW_RESET; }
  else if (!strcmp(c, "cd_set"))    { m.type = CMD_CD_SET; m.i1 = getInt(json, "h", 0); m.i2 = getInt(json, "m", 0); m.f1 = (float)getInt(json, "s", 0); }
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
  else return false;

  out = m;
  return true;
}

String buildStatusJson(const RobotSnapshot& snap, const NetSummary& net) {
  const ClockSnapshot& c = snap.clk;
  String escSsid = MemoryFs::jsonEscape(net.ssid);
  String escSpSt = MemoryFs::jsonEscape(net.speedStatus);
  String escWk   = MemoryFs::jsonEscape(wakeReasonToName(snap.wakeReason));

  String out;
  out.reserve(1024);

  appendf(out,
    "{\"h12\":%u,\"min\":%u,\"sec\":%u,\"pm\":%u,\"day\":%u,\"mon\":%u,\"yr\":%u,\"wd\":%u,"
    "\"ntp\":%u,\"rs\":%.6f,\"err\":%ld,\"sc\":%lu,"
    "\"swRun\":%u,\"swMs\":%lu,\"swLaps\":%lu,"
    "\"cdRun\":%u,\"cdMs\":%lu,\"cdTot\":%lu,"
    "\"cpu\":%u,\"heap\":%lu,\"slpR\":%u,\"wk\":\"%s\",",
    c.hour12, c.minute, c.second, c.isPm ? 1 : 0, c.day, c.month, c.year, c.wday,
    c.ntpSynced ? 1 : 0, c.rtcScale, (long)c.lastErrMs, (unsigned long)c.syncCount,
    c.swRunning ? 1 : 0, (unsigned long)c.swElapsedMs, (unsigned long)c.swTotalLaps,
    c.cdRunning ? 1 : 0, (unsigned long)c.cdRemainMs, (unsigned long)c.cdTotalMs,
    snap.cpuMhz, (unsigned long)snap.freeHeap, snap.sleepIdleRemainS, escWk.c_str());

  appendf(out,
    "\"ap\":%u,\"sta\":%u,\"rssi\":%d,\"ssid\":\"%s\",\"ip\":\"%s\","
    "\"pOk\":%u,\"pMs\":%.1f,\"pAvg\":%.1f,\"pLoss\":%u,"
    "\"dl\":%.2f,\"ul\":%.2f,\"spSt\":\"%s\",",
    net.apMode ? 1 : 0, net.staConnected ? 1 : 0, (int)net.rssi, escSsid.c_str(),
    net.staConnected ? net.staIp : net.apIp,
    net.pingOk ? 1 : 0, net.lastPingMs, net.avgPingMs, net.lossPct,
    net.downMbps, net.upMbps, escSpSt.c_str());

  appendf(out,
    "\"lCmd\":%d,\"rCmd\":%d,\"roam\":%u,\"rmToday\":%u,\"rmMax\":%u,\"ble\":%u,\"bleC\":%u,"
    "\"ta\":[%u,%u,%u,%u],\"tr\":[%u,%u,%u,%u],\"tb\":[%u,%u,%u,%u]}",
    (int)snap.leftCmd, (int)snap.rightCmd, snap.autoRoamEnabled ? 1 : 0,
    snap.roamMovesToday, snap.roamMaxMovesDay, snap.bleEnabled ? 1 : 0, snap.bleConnected ? 1 : 0,
    snap.touchActive[0]?1:0, snap.touchActive[1]?1:0, snap.touchActive[2]?1:0, snap.touchActive[3]?1:0,
    snap.touchRaw[0], snap.touchRaw[1], snap.touchRaw[2], snap.touchRaw[3],
    snap.touchBase[0], snap.touchBase[1], snap.touchBase[2], snap.touchBase[3]);

  return out;
}
