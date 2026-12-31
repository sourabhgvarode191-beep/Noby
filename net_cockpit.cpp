#include "net_cockpit.h"
#include "web_assets.h"
#include "memory_fs.h"
#include "rtc_clock.h"
#include "net_diag.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <base64.h>
#include <mbedtls/sha1.h>
#include <string.h>

NetCockpit netCockpit;

static WebServer httpServer(80);
static DNSServer dnsServer;
static WiFiServer wsServer(WS_PORT);
static WiFiClient wsClients[MAX_WS_CLIENTS];

static RobotSnapshot gLatestSnap;
static portMUX_TYPE  gSnapMux = portMUX_INITIALIZER_UNLOCKED;

static uint8_t SPEED_CHUNK[4096];
static bool    gSpeedChunkInit = false;

// ---- Tiny JSON extractors ----
static bool wsKeyPos(const char* s, const char* key, const char*& val) {
  char pat[24];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(s, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == ':') p++;
  val = p;
  return *p != '\0';
}

static bool wsGetStr(const char* s, const char* key, char* out, size_t len) {
  const char* p = nullptr;
  if (!wsKeyPos(s, key, p) || *p != '"') return false;
  p++;
  size_t w = 0;
  while (*p && *p != '"' && w + 1 < len) {
    if (*p == '\\' && *(p + 1)) p++;
    out[w++] = *p++;
  }
  out[w] = '\0';
  return true;
}

static int wsGetInt(const char* s, const char* key, int defVal) {
  const char* p = nullptr;
  if (!wsKeyPos(s, key, p)) return defVal;
  return atoi(p);
}

// ---- RFC 6455 helpers ----
static bool wsSendText(WiFiClient& c, const String& payload) {
  if (!c.connected()) return false;
  size_t len = payload.length();
  uint8_t hdr[4];
  size_t hlen = 0;
  hdr[0] = 0x81;
  if (len <= 125) {
    hdr[1] = (uint8_t)len;
    hlen = 2;
  } else if (len <= 65535) {
    hdr[1] = 126;
    hdr[2] = (uint8_t)(len >> 8);
    hdr[3] = (uint8_t)(len & 0xFF);
    hlen = 4;
  } else return false;
  c.setTimeout(150);
  if (c.write(hdr, hlen) != hlen) { c.stop(); return false; }
  if (c.write((const uint8_t*)payload.c_str(), len) != len) { c.stop(); return false; }
  return true;
}

static bool isAllowedWsOrigin(const String& origin) {
  if (!origin.length()) return true; // Non-browser native clients omit Origin
  String o = origin;
  o.trim();
  o.toLowerCase();
  if (o.startsWith("http://")) o = o.substring(7);
  else if (o.startsWith("https://")) o = o.substring(8);
  else return false;
  int slash = o.indexOf('/');
  if (slash >= 0) o = o.substring(0, slash);
  int colon = o.indexOf(':');
  if (colon >= 0) o = o.substring(0, colon);

  if (o == "192.168.4.1" || o == MDNS_HOSTNAME ".local") return true;
  String apIp = WiFi.softAPIP().toString();
  if (apIp.length() && o == apIp) return true;
  if (WiFi.status() == WL_CONNECTED) {
    String staIp = WiFi.localIP().toString();
    if (staIp.length() && o == staIp) return true;
  }
  return false;
}

static bool wsHandshake(WiFiClient& c) {
  String key, origin, line;
  unsigned long deadline = millis() + 350;
  while (!timeReached((uint32_t)millis(), (uint32_t)deadline)) {
    if (!c.available()) { delay(1); continue; }
    char ch = (char)c.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      if (line.length() == 0) break;
      String low = line;
      low.toLowerCase();
      if (low.startsWith("sec-websocket-key:")) {
        key = line.substring(line.indexOf(':') + 1);
        key.trim();
      } else if (low.startsWith("origin:")) {
        origin = line.substring(line.indexOf(':') + 1);
        origin.trim();
      }
      line = "";
    } else if (line.length() < 256) line += ch;
  }
  if (!key.length()) return false;
  if (!isAllowedWsOrigin(origin)) {
    c.print("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
    return false;
  }
  String magic = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t hash[20];
  mbedtls_sha1((const unsigned char*)magic.c_str(), magic.length(), hash);
  String accept = base64::encode(hash, 20);
  c.printf("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", accept.c_str());
  c.setNoDelay(true);
  return true;
}

static int wsReadTextFrame(WiFiClient& c, char* out, size_t maxLen) {
  if (c.available() < 2) return 0;
  uint8_t b0 = (uint8_t)c.read();
  uint8_t b1 = (uint8_t)c.read();
  uint8_t opcode = b0 & 0x0F;
  if (opcode == 0x8) return -1;
  bool masked = (b1 & 0x80) != 0;
  uint32_t len = b1 & 0x7F;
  if (len == 126) {
    unsigned long dl = millis() + 40;
    while (c.available() < 2 && !timeReached((uint32_t)millis(), (uint32_t)dl)) delay(1);
    if (c.available() < 2) return -1;
    len = ((uint32_t)c.read() << 8) | (uint32_t)c.read();
  } else if (len == 127) return -1;
  if (len > 4096) return -1; // Reject absurd frames immediately and drop client
  uint8_t mask[4] = {0};
  if (masked) {
    unsigned long dl = millis() + 40;
    while (c.available() < 4 && !timeReached((uint32_t)millis(), (uint32_t)dl)) delay(1);
    if (c.available() < 4) return -1;
    c.read(mask, 4);
  }
  bool oversized = (len >= maxLen);
  size_t keep = oversized ? 0 : len;
  size_t got = 0;
  unsigned long dl = millis() + 120;
  while (got < len) {
    if (timeReached((uint32_t)millis(), (uint32_t)dl)) return -1;
    if (c.available()) {
      uint8_t ch = (uint8_t)c.read();
      if (masked) ch ^= mask[got % 4];
      if (got < keep) out[got] = (char)ch;
      got++;
    } else delay(1);
  }
  if (oversized) {
    out[0] = '\0';
    return 0; // Drained cleanly so subsequent frames stay synchronized
  }
  out[keep] = '\0';
  if (opcode == 0x9) {
    // Reply to WebSocket PING with PONG
    if (keep <= 125) {
      uint8_t phdr[2] = { 0x8A, (uint8_t)keep };
      c.setTimeout(100);
      c.write(phdr, 2);
      if (keep > 0) c.write((const uint8_t*)out, keep);
    }
    return 0;
  }
  if (opcode == 0xA) return 0; // PONG
  return (opcode == 0x1) ? (int)keep : 0;
}

void NetCockpit::begin(RobotConfig* cfg, AlarmItem alarms[MAX_ALARMS], WifiProfile wifiList[], int* wifiCount, QueueHandle_t cmdQueue, bool startInApMode) {
  _cfg = cfg;
  _alarms = alarms;
  _wifiList = wifiList;
  _wifiCount = wifiCount;
  _cmdQ = cmdQueue;
  _lastHttpActivityMs = millis();
  memset(&gLatestSnap, 0, sizeof(gLatestSnap));

  WiFi.persistent(false);
  setupRoutes();

  if (startInApMode || !_wifiList || !_wifiCount || !memoryFs.hasSavedWifi(_wifiList, *_wifiCount)) {
    enterSetupApMode();
  } else {
    connectBestSavedWifi();
  }

  // Must start servers AFTER WiFi.mode() initializes lwIP!
  httpServer.begin();
  wsServer.begin();
}

void NetCockpit::enterSetupApMode() {
  netDiag.setPaused(true);
  _apMode = false;
  _staConnecting = false;
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    if (wsClients[i]) wsClients[i].stop();
    _wsAuthed[i] = false;
    _wsAuthFails[i] = 0;
  }
  if (_dnsStarted) { dnsServer.stop(); _dnsStarted = false; }

  WiFi.disconnect(false, false);
  delay(60);
  WiFi.mode(WIFI_OFF);
  delay(150);
  WiFi.mode(WIFI_AP);
  delay(120);
  WiFi.setSleep(false);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));

  const char* ssid = (_cfg && _cfg->apSsid[0]) ? _cfg->apSsid : DEFAULT_AP_SSID;
  const char* pass = (_cfg && strlen(_cfg->apPass) >= 8) ? _cfg->apPass : DEFAULT_AP_PASS;
  bool ok = WiFi.softAP(ssid, pass, 6, 0, 4);
  if (!ok) {
    delay(200);
    WiFi.mode(WIFI_AP);
    delay(120);
    ok = WiFi.softAP(ssid, pass, 6, 0, 4);
  }
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  delay(80);
  _apMode = ok;
  strlcpy(_curSsid, ssid, sizeof(_curSsid));

  if (ok && !_dnsStarted) {
    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(53, "*", WiFi.softAPIP());
    _dnsStarted = true;
  }
  if (ok && !_mdnsStarted && MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("ws", "tcp", WS_PORT);
    _mdnsStarted = true;
  }
  Serial.printf("[NET] Setup AP '%s' ok=%d ch=6 tx=19.5dBm ip=%s\n",
                ssid, ok ? 1 : 0, WiFi.softAPIP().toString().c_str());
}

void NetCockpit::startCandidate(int pos) {
  if (!_wifiList || pos < 0 || pos >= _candCount) return;
  int p = _candOrder[pos];
  strlcpy(_curSsid, _wifiList[p].ssid, sizeof(_curSsid));
  _staConnecting = true;
  _ntpSyncedThisConn = false;
  _staAttemptStartMs = millis();
  WiFi.disconnect(false, false);
  delay(40);
  WiFi.begin(_wifiList[p].ssid, _wifiList[p].pass);
  Serial.printf("[NET] Trying (%d/%d) '%s'...\n", pos + 1, _candCount, _curSsid);
}

void NetCockpit::connectBestSavedWifi() {
  int cnt = _wifiCount ? *_wifiCount : 0;
  if (!_wifiList || !memoryFs.hasSavedWifi(_wifiList, cnt)) {
    enterSetupApMode();
    return;
  }

  netDiag.setPaused(true);
  _apMode = false;
  if (_dnsStarted) { dnsServer.stop(); _dnsStarted = false; }
  WiFi.softAPdisconnect(true);
  delay(50);
  WiFi.mode(WIFI_STA);
  delay(80);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);

  // Scan nearby networks and rank ALL matching saved profiles strongest-first
  int bestRssi[MAX_WIFI_PROFILES];
  bool seen[MAX_WIFI_PROFILES];
  for (int p = 0; p < cnt; p++) { bestRssi[p] = -999; seen[p] = false; }

  int n = WiFi.scanNetworks(false, false, false, 180);
  for (int i = 0; i < n; i++) {
    String ss = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    for (int p = 0; p < cnt; p++) {
      if (_wifiList[p].ssid[0] && ss == _wifiList[p].ssid && rssi > bestRssi[p]) {
        bestRssi[p] = rssi;
        seen[p] = true;
      }
    }
  }
  WiFi.scanDelete();

  _candCount = 0;
  bool used[MAX_WIFI_PROFILES] = {false};
  // First add visible saved networks sorted strongest RSSI -> weakest
  while (_candCount < cnt) {
    int pick = -1;
    int pickRssi = -999;
    for (int p = 0; p < cnt; p++) {
      if (!used[p] && seen[p] && bestRssi[p] > pickRssi) {
        pickRssi = bestRssi[p];
        pick = p;
      }
    }
    if (pick < 0) break;
    used[pick] = true;
    _candOrder[_candCount++] = pick;
  }
  // Then append saved networks not visible (hidden SSIDs or temporary dip)
  for (int p = 0; p < cnt; p++) {
    if (!used[p] && _wifiList[p].ssid[0]) {
      _candOrder[_candCount++] = p;
    }
  }

  _candIdx = 0;
  if (_candCount == 0) {
    enterSetupApMode();
    return;
  }
  startCandidate(0);
}

void NetCockpit::shutdownWifiForSleep() {
  netDiag.setPaused(true);
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    if (wsClients[i]) wsClients[i].stop();
    _wsAuthed[i] = false;
    _wsAuthFails[i] = 0;
  }
  if (_dnsStarted) { dnsServer.stop(); _dnsStarted = false; }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void NetCockpit::sendCmd(const CommandMsg& cmd) {
  if (_cmdQ) xQueueSend(_cmdQ, &cmd, 0);
}

void NetCockpit::getNetSummary(NetSummary& out) const {
  out.apMode = _apMode;
  out.staConnected = (WiFi.status() == WL_CONNECTED);
  out.staConnecting = _staConnecting;
  out.rssi = out.staConnected ? (int8_t)WiFi.RSSI() : 0;
  strlcpy(out.ssid, out.staConnected ? WiFi.SSID().c_str() : _curSsid, sizeof(out.ssid));
  strlcpy(out.apIp, _apMode ? WiFi.softAPIP().toString().c_str() : "", sizeof(out.apIp));
  strlcpy(out.staIp, out.staConnected ? WiFi.localIP().toString().c_str() : "", sizeof(out.staIp));
  out.wsClients = _wsCount;
  out.lastHttpActivityMs = _lastHttpActivityMs;

  NetDiagState ds;
  netDiag.getState(ds);
  out.pingOk = ds.pingOk;
  out.lastPingMs = ds.lastPingMs;
  out.avgPingMs = ds.avgPingMs;
  out.lossPct = ds.lossPct;
  out.downMbps = ds.downMbps;
  out.upMbps = ds.upMbps;
  out.speedRunning = ds.speedRunning;
  strlcpy(out.pingTarget, ds.pingIp, sizeof(out.pingTarget));
  strlcpy(out.speedStatus, ds.speedStatus, sizeof(out.speedStatus));
}

bool NetCockpit::checkPin(const char* supplied) {
  if (!_cfg || !_cfg->authPin[0]) return false;
  uint32_t now = (uint32_t)millis();
  if (_authLockUntilMs != 0 && !timeReached(now, _authLockUntilMs)) return false;
  if (_authLockUntilMs != 0 && timeReached(now, _authLockUntilMs)) {
    _authLockUntilMs = 0;
    _authFailCount = 0;
  }
  if (MemoryFs::constTimeEq(supplied, _cfg->authPin)) {
    _authFailCount = 0;
    return true;
  }
  if (_authFailCount < 255) _authFailCount++;
  if (_authFailCount >= 5) {
    _authLockUntilMs = now + 15000UL;
  }
  return false;
}

bool NetCockpit::isAuthorizedHttp() {
  if (!httpServer.hasHeader("X-Noby-Pin")) {
    uint32_t now = (uint32_t)millis();
    bool locked = (_authLockUntilMs != 0 && !timeReached(now, _authLockUntilMs));
    httpServer.send(locked ? 429 : 401, "application/json",
                    locked ? "{\"ok\":false,\"error\":\"locked\"}" : "{\"ok\":false,\"error\":\"pin required\"}");
    return false;
  }
  String pin = httpServer.header("X-Noby-Pin");
  if (!checkPin(pin.c_str())) {
    uint32_t now = (uint32_t)millis();
    bool locked = (_authLockUntilMs != 0 && !timeReached(now, _authLockUntilMs));
    httpServer.send(locked ? 429 : 401, "application/json",
                    locked ? "{\"ok\":false,\"error\":\"locked\"}" : "{\"ok\":false,\"error\":\"invalid pin\"}");
    return false;
  }
  return true;
}

void NetCockpit::handleWsCommand(const char* json, int clientIdx) {
  touchActivity();
  char c[20] = {0};
  if (!wsGetStr(json, "c", c, sizeof(c))) return;
  if (clientIdx >= 0 && clientIdx < MAX_WS_CLIENTS) {
    if (!strcmp(c, "auth")) {
      char pin[16] = {0};
      wsGetStr(json, "pin", pin, sizeof(pin));
      if (checkPin(pin)) {
        _wsAuthed[clientIdx] = true;
        _wsAuthFails[clientIdx] = 0;
        if (wsClients[clientIdx] && wsClients[clientIdx].connected()) {
          wsSendText(wsClients[clientIdx], "{\"auth\":true}");
        }
      } else {
        _wsAuthed[clientIdx] = false;
        _wsAuthFails[clientIdx]++;
        if (wsClients[clientIdx] && wsClients[clientIdx].connected()) {
          wsSendText(wsClients[clientIdx], "{\"auth\":false}");
          if (_wsAuthFails[clientIdx] >= 3) {
            wsClients[clientIdx].stop();
          }
        }
      }
      return;
    }
    if (!_wsAuthed[clientIdx]) return;
  }
  CommandMsg m{};
  if      (!strcmp(c, "drive"))     { m.type = CMD_DRIVE; m.i1 = wsGetInt(json, "x", 0); m.i2 = wsGetInt(json, "y", 0); }
  else if (!strcmp(c, "stop"))      { m.type = CMD_STOP; }
  else if (!strcmp(c, "happy"))     { m.type = CMD_HAPPY; }
  else if (!strcmp(c, "face"))      { m.type = CMD_SET_FACE; m.i1 = wsGetInt(json, "v", 0); m.i2 = wsGetInt(json, "ms", 2400); }
  else if (!strcmp(c, "say"))       { m.type = CMD_SAY; wsGetStr(json, "t", m.text, sizeof(m.text)); }
  else if (!strcmp(c, "page"))      { m.type = CMD_SET_PAGE; m.i1 = wsGetInt(json, "v", 0); }
  else if (!strcmp(c, "sw_tog"))    { m.type = CMD_SW_TOGGLE; }
  else if (!strcmp(c, "sw_lap"))    { m.type = CMD_SW_LAP; }
  else if (!strcmp(c, "sw_rst"))    { m.type = CMD_SW_RESET; }
  else if (!strcmp(c, "cd_set"))    { m.type = CMD_CD_SET; m.i1 = wsGetInt(json, "h", 0); m.i2 = wsGetInt(json, "m", 0); m.f1 = (float)wsGetInt(json, "s", 0); }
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

void NetCockpit::pollWebSockets() {
  if (wsServer.hasClient()) {
    WiFiClient nc = wsServer.available();
    if (nc && wsHandshake(nc)) {
      bool placed = false;
      for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (!wsClients[i] || !wsClients[i].connected()) {
          wsClients[i] = nc;
          wsClients[i].setNoDelay(true);
          _wsAuthed[i] = false;
          _wsAuthFails[i] = 0;
          placed = true;
          touchActivity();
          break;
        }
      }
      if (!placed) nc.stop();
    } else nc.stop();
  }

  uint8_t count = 0;
  char rxBuf[192];
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    if (wsClients[i] && wsClients[i].connected()) {
      count++;
      while (wsClients[i].available() >= 2) {
        int r = wsReadTextFrame(wsClients[i], rxBuf, sizeof(rxBuf));
        if (r < 0) { wsClients[i].stop(); _wsAuthed[i] = false; count--; break; }
        if (r > 0) handleWsCommand(rxBuf, i);
      }
    } else {
      _wsAuthed[i] = false;
    }
  }
  _wsCount = count;
}

String NetCockpit::buildStatusJson(const RobotSnapshot& snap) {
  NetSummary ns;
  getNetSummary(ns);
  const ClockSnapshot& c = snap.clk;
  String escSsid = MemoryFs::jsonEscape(ns.ssid);
  String escSpSt = MemoryFs::jsonEscape(ns.speedStatus);
  String escWk   = MemoryFs::jsonEscape(wakeReasonToName(snap.wakeReason));
  char buf[768];
  snprintf(buf, sizeof(buf),
    "{\"h12\":%u,\"min\":%u,\"sec\":%u,\"pm\":%u,\"day\":%u,\"mon\":%u,\"yr\":%u,\"wd\":%u,"
    "\"ntp\":%u,\"rs\":%.6f,\"err\":%ld,\"sc\":%lu,"
    "\"swRun\":%u,\"swMs\":%lu,\"swLaps\":%lu,"
    "\"cdRun\":%u,\"cdMs\":%lu,\"cdTot\":%lu,"
    "\"cpu\":%u,\"heap\":%lu,\"slpR\":%u,\"wk\":\"%s\","
    "\"ap\":%u,\"sta\":%u,\"rssi\":%d,\"ssid\":\"%s\",\"ip\":\"%s\","
    "\"pOk\":%u,\"pMs\":%.1f,\"pAvg\":%.1f,\"pLoss\":%u,"
    "\"dl\":%.2f,\"ul\":%.2f,\"spSt\":\"%s\","
    "\"lCmd\":%d,\"rCmd\":%d,\"roam\":%u,\"rmToday\":%u,\"rmMax\":%u,\"ble\":%u,\"bleC\":%u,"
    "\"ta\":[%u,%u,%u,%u],\"tr\":[%u,%u,%u,%u],\"tb\":[%u,%u,%u,%u]}",
    c.hour12, c.minute, c.second, c.isPm ? 1 : 0, c.day, c.month, c.year, c.wday,
    c.ntpSynced ? 1 : 0, c.rtcScale, (long)c.lastErrMs, (unsigned long)c.syncCount,
    c.swRunning ? 1 : 0, (unsigned long)c.swElapsedMs, (unsigned long)c.swTotalLaps,
    c.cdRunning ? 1 : 0, (unsigned long)c.cdRemainMs, (unsigned long)c.cdTotalMs,
    snap.cpuMhz, (unsigned long)snap.freeHeap, snap.sleepIdleRemainS, escWk.c_str(),
    ns.apMode ? 1 : 0, ns.staConnected ? 1 : 0, (int)ns.rssi, escSsid.c_str(),
    ns.staConnected ? ns.staIp : ns.apIp,
    ns.pingOk ? 1 : 0, ns.lastPingMs, ns.avgPingMs, ns.lossPct,
    ns.downMbps, ns.upMbps, escSpSt.c_str(),
    (int)snap.leftCmd, (int)snap.rightCmd, snap.autoRoamEnabled ? 1 : 0,
    snap.roamMovesToday, snap.roamMaxMovesDay, snap.bleEnabled ? 1 : 0, snap.bleConnected ? 1 : 0,
    snap.touchActive[0]?1:0, snap.touchActive[1]?1:0, snap.touchActive[2]?1:0, snap.touchActive[3]?1:0,
    snap.touchRaw[0], snap.touchRaw[1], snap.touchRaw[2], snap.touchRaw[3],
    snap.touchBase[0], snap.touchBase[1], snap.touchBase[2], snap.touchBase[3]
  );
  return String(buf);
}

void NetCockpit::broadcastTelemetry(const RobotSnapshot& snap) {
  if (_wsCount == 0) return;
  bool anyAuthed = false;
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    if (wsClients[i] && wsClients[i].connected() && _wsAuthed[i]) { anyAuthed = true; break; }
  }
  if (!anyAuthed) return;
  String j = buildStatusJson(snap);
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    if (wsClients[i] && wsClients[i].connected() && _wsAuthed[i]) wsSendText(wsClients[i], j);
  }
}

void NetCockpit::setupRoutes() {
  const char* hdrKeys[] = { "X-Noby-Pin", "Origin", "Host" };
  httpServer.collectHeaders(hdrKeys, 3);

  httpServer.on("/", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send_P(200, "text/html", INDEX_HTML);
  });

  httpServer.on("/api/auth/check", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.onNotFound([this]() {
    touchActivity();
    if (_apMode) {
      httpServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
      httpServer.send(302, "text/plain", "");
    } else httpServer.send(404, "text/plain", "Not found");
  });

  httpServer.on("/api/status", HTTP_GET, [this]() {
    touchActivity();
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux); snap = gLatestSnap; portEXIT_CRITICAL(&gSnapMux);
    httpServer.send(200, "application/json", buildStatusJson(snap));
  });

  httpServer.on("/api/history", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send(200, "application/json", netDiag.getHistoryJson());
  });

  httpServer.on("/api/cmd", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    if (httpServer.hasArg("plain")) handleWsCommand(httpServer.arg("plain").c_str(), -1);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/config", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send(200, "application/json", memoryFs.serializeConfigJson(*_cfg));
  });

  httpServer.on("/api/config", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    if (!httpServer.hasArg("plain")) { httpServer.send(400, "text/plain", "Bad body"); return; }
    memoryFs.applyConfigJson(httpServer.arg("plain"), *_cfg);
    _cfg->firstBootDone = true;
    memoryFs.saveConfig(*_cfg);
    CommandMsg m{}; m.type = CMD_APPLY_CONFIG; sendCmd(m);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/wifi", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send(200, "application/json", memoryFs.serializeWifiJson(_wifiList, _wifiCount ? *_wifiCount : 0, true));
  });

  httpServer.on("/api/wifi", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    if (!httpServer.hasArg("plain") || !_wifiList || !_wifiCount) {
      httpServer.send(400, "text/plain", "Bad body");
      return;
    }
    static WifiProfile tmp[MAX_WIFI_PROFILES];
    int newCnt = memoryFs.applyWifiJson(httpServer.arg("plain"), _wifiList, *_wifiCount, tmp, MAX_WIFI_PROFILES);
    memcpy(_wifiList, tmp, sizeof(WifiProfile) * MAX_WIFI_PROFILES);
    *_wifiCount = newCnt;
    memoryFs.saveWifiList(_wifiList, *_wifiCount);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/alarms", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send(200, "application/json", memoryFs.serializeAlarmsJson(_alarms));
  });

  httpServer.on("/api/alarms", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    if (!httpServer.hasArg("plain")) { httpServer.send(400, "text/plain", "Bad body"); return; }
    memoryFs.applyAlarmsJson(httpServer.arg("plain"), _alarms);
    memoryFs.saveAlarms(_alarms);
    CommandMsg m{}; m.type = CMD_ALARM_SAVE; sendCmd(m);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/laps", HTTP_GET, [this]() {
    touchActivity();
    httpServer.send(200, "application/json", rtcClock.swLapsJson());
  });

  httpServer.on("/api/wifi/scan", HTTP_GET, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    netDiag.setPaused(true);
    if (_apMode) { WiFi.mode(WIFI_AP_STA); delay(60); }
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
    if (_apMode) { WiFi.mode(WIFI_AP); WiFi.setTxPower(WIFI_POWER_19_5dBm); }
    else netDiag.setPaused(false);
    httpServer.send(200, "application/json", j);
  });

  httpServer.on("/api/speed/down", HTTP_GET, [this]() {
    touchActivity();
    if (!gSpeedChunkInit) { memset(SPEED_CHUNK, 0xA5, sizeof(SPEED_CHUNK)); gSpeedChunkInit = true; }
    int kb = httpServer.hasArg("kb") ? clampI(httpServer.arg("kb").toInt(), 64, 2048) : 512;
    size_t total = (size_t)kb * 1024UL;
    WiFiClient c = httpServer.client();
    c.setNoDelay(true);
    c.printf("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", (unsigned)total);
    size_t sent = 0;
    while (sent < total && c.connected()) {
      size_t chunk = (total - sent > sizeof(SPEED_CHUNK)) ? sizeof(SPEED_CHUNK) : (total - sent);
      size_t w = c.write(SPEED_CHUNK, chunk);
      if (w == 0) break;
      sent += w;
    }
    c.flush();
    c.stop();
  });

  static uint32_t s_upBytes = 0;
  static uint32_t s_upStartMs = 0;
  static bool s_upAuthed = false;
  httpServer.on("/api/speed/up", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    uint32_t dt = elapsedMs((uint32_t)millis(), s_upStartMs);
    if (dt > 0 && s_upBytes > 0) {
      float upMbps = ((float)s_upBytes * 8.0f) / ((float)dt * 1000.0f);
      netDiag.setLanSpeedResult(-1.0f, upMbps);
    }
    httpServer.send(200, "application/json", "{\"ok\":true}");
  }, [this]() {
    touchActivity();
    HTTPUpload& up = httpServer.upload();
    if (up.status == UPLOAD_FILE_START) {
      s_upAuthed = httpServer.hasHeader("X-Noby-Pin") && checkPin(httpServer.header("X-Noby-Pin").c_str());
      s_upBytes = 0;
      s_upStartMs = millis();
    } else if (up.status == UPLOAD_FILE_WRITE && s_upAuthed) {
      s_upBytes += up.currentSize;
    }
  });

  httpServer.on("/api/speed/report", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    float dl = httpServer.hasArg("dl") ? httpServer.arg("dl").toFloat() : -1.0f;
    float ul = httpServer.hasArg("ul") ? httpServer.arg("ul").toFloat() : -1.0f;
    netDiag.setLanSpeedResult(dl, ul);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/backup", HTTP_GET, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    String j = "{\"config\":" + memoryFs.serializeConfigJson(*_cfg)
             + ",\"alarms\":" + memoryFs.serializeAlarmsJson(_alarms)
             + ",\"wifi\":"   + memoryFs.serializeWifiJson(_wifiList, _wifiCount ? *_wifiCount : 0, true)
             + "}";
    httpServer.sendHeader("Content-Disposition", "attachment; filename=noby-backup.json");
    httpServer.send(200, "application/json", j);
  });

  httpServer.on("/api/restore", HTTP_POST, [this]() {
    touchActivity();
    if (!isAuthorizedHttp()) return;
    if (!httpServer.hasArg("plain")) { httpServer.send(400, "application/json", "{\"ok\":false,\"error\":\"bad body\"}"); return; }
    String body = httpServer.arg("plain");
    if (!MemoryFs::isValidJson(body.c_str())) {
      httpServer.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
      return;
    }
    memoryFs.applyConfigJson(body, *_cfg);
    memoryFs.saveConfig(*_cfg);
    if (body.indexOf("\"hour24\"") >= 0) {
      const char* ap = strstr(body.c_str(), "\"alarms\"");
      String alSlice = ap ? String(ap) : body;
      memoryFs.applyAlarmsJson(alSlice, _alarms);
      memoryFs.saveAlarms(_alarms);
      CommandMsg am{}; am.type = CMD_ALARM_SAVE; sendCmd(am);
    }
    const char* wp = strstr(body.c_str(), "\"wifi\"");
    if (wp && _wifiList && _wifiCount) {
      static WifiProfile tmpWifi[MAX_WIFI_PROFILES];
      int newCnt = memoryFs.applyWifiJson(String(wp), _wifiList, *_wifiCount, tmpWifi, MAX_WIFI_PROFILES);
      memcpy(_wifiList, tmpWifi, sizeof(WifiProfile) * MAX_WIFI_PROFILES);
      *_wifiCount = newCnt;
      memoryFs.saveWifiList(_wifiList, *_wifiCount);
    }
    CommandMsg m{}; m.type = CMD_APPLY_CONFIG; sendCmd(m);
    httpServer.send(200, "application/json", "{\"ok\":true,\"note\":\"Wi-Fi passwords are not stored in backups\"}");
  });
}

void NetCockpit::tick(unsigned long now, const RobotSnapshot& snap) {
  portENTER_CRITICAL(&gSnapMux);
  gLatestSnap = snap;
  portEXIT_CRITICAL(&gSnapMux);

  if (_dnsStarted) dnsServer.processNextRequest();
  httpServer.handleClient();
  pollWebSockets();

  if (elapsedMs((uint32_t)now, (uint32_t)_lastTeleMs) >= TELEMETRY_TICK_MS) {
    _lastTeleMs = now;
    broadcastTelemetry(snap);
  }

  if (elapsedMs((uint32_t)now, (uint32_t)_lastStaCheckMs) >= 1000UL) {
    _lastStaCheckMs = now;
    if (_staConnecting && WiFi.status() == WL_CONNECTED) {
      _staConnecting = false;
      WiFi.setSleep(false);
      netDiag.setPaused(false);
      strlcpy(_curSsid, WiFi.SSID().c_str(), sizeof(_curSsid));
      if (!_mdnsStarted && MDNS.begin(MDNS_HOSTNAME)) {
        MDNS.addService("http", "tcp", 80);
        MDNS.addService("ws", "tcp", WS_PORT);
        _mdnsStarted = true;
      }
      Serial.printf("[NET] Connected '%s' IP=%s RSSI=%d (http://%s.local)\n",
                    _curSsid, WiFi.localIP().toString().c_str(), WiFi.RSSI(), MDNS_HOSTNAME);
      if (!_ntpSyncedThisConn) {
        _ntpSyncedThisConn = true;
        CommandMsg m{}; m.type = CMD_SYNC_NTP; sendCmd(m);
        CommandMsg p{}; p.type = CMD_PING_NOW; sendCmd(p);
        CommandMsg sp{}; sp.type = CMD_SPEEDTEST_WAN; sendCmd(sp);
      }
    } else if (_staConnecting && (elapsedMs((uint32_t)now, (uint32_t)_staAttemptStartMs) > 10000UL) && !_apMode) {
      // Automatically try next saved Wi-Fi profile!
      _candIdx++;
      if (_candIdx < _candCount) {
        startCandidate(_candIdx);
      } else {
        Serial.println("[NET] All saved Wi-Fi failed — opening Setup AP fallback");
        enterSetupApMode();
      }
    } else if (!_staConnecting && !_apMode && WiFi.status() != WL_CONNECTED
               && _wifiList && _wifiCount && memoryFs.hasSavedWifi(_wifiList, *_wifiCount)) {
      static unsigned long lastReconnMs = 0;
      if (elapsedMs((uint32_t)now, (uint32_t)lastReconnMs) >= 15000UL) {
        lastReconnMs = now;
        Serial.println("[NET] STA lost — retrying strongest saved Wi-Fi...");
        connectBestSavedWifi();
      }
    } else if (_apMode && WiFi.softAPgetStationNum() == 0
               && _wifiList && _wifiCount && memoryFs.hasSavedWifi(_wifiList, *_wifiCount)) {
      // Retry saved networks every 3 min when nobody is connected to Setup AP
      static unsigned long lastApRetryMs = 0;
      if (elapsedMs((uint32_t)now, (uint32_t)lastApRetryMs) >= 180000UL) {
        lastApRetryMs = now;
        Serial.println("[NET] AP idle — retrying saved Wi-Fi networks...");
        connectBestSavedWifi();
      }
    }
  }
}
