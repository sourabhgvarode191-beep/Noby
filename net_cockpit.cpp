#include "net_cockpit.h"
#include "web_assets.h"
#include "memory_fs.h"
#include "brain_ai.h"
#include "groq_ai.h"
#include "oled_ui.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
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

// ---- Tiny JSON extractors for WebSocket commands ----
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

static float wsGetFloat(const char* s, const char* key, float defVal) {
  const char* p = nullptr;
  if (!wsKeyPos(s, key, p)) return defVal;
  return (float)atof(p);
}

void NetCockpit::begin(RobotConfig* cfg, QueueHandle_t cmdQueue) {
  _cfg  = cfg;
  _cmdQ = cmdQueue;
  memset(&gLatestSnap, 0, sizeof(gLatestSnap));

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false); // crisp low-latency WS drive

  const char* ssid = (_cfg && _cfg->apSsid[0]) ? _cfg->apSsid : DEFAULT_AP_SSID;
  const char* pass = (_cfg && strlen(_cfg->apPass) >= 8) ? _cfg->apPass : DEFAULT_AP_PASS;
  WiFi.softAP(ssid, pass);
  Serial.printf("[NET] AP '%s' up at %s\n", ssid, WiFi.softAPIP().toString().c_str());

  // Captive portal DNS
  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.start(53, "*", WiFi.softAPIP());

  reconnectSta();

  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("ws",   "tcp", WS_PORT);
    _mdnsStarted = true;
    Serial.printf("[NET] mDNS ready: http://%s.local\n", MDNS_HOSTNAME);
  }

  setupRoutes();
  httpServer.begin();
  wsServer.begin();
  Serial.printf("[NET] HTTP :80 and WebSocket :%d started\n", WS_PORT);
}

void NetCockpit::reconnectSta() {
  if (_cfg && _cfg->staSsid[0]) {
    Serial.printf("[NET] Joining Wi-Fi STA '%s'...\n", _cfg->staSsid);
    WiFi.begin(_cfg->staSsid, _cfg->staPass);
    _staConnecting = true;
  } else {
    WiFi.disconnect(false);
    _staConnecting = false;
  }
}

void NetCockpit::sendCmd(const CommandMsg& cmd) {
  if (_cmdQ) {
    xQueueSend(_cmdQ, &cmd, 0);
  }
}

void NetCockpit::getNetSummary(NetSummary& out) const {
  out.staConnected = (WiFi.status() == WL_CONNECTED);
  strlcpy(out.apIp,  WiFi.softAPIP().toString().c_str(), sizeof(out.apIp));
  if (out.staConnected) {
    strlcpy(out.staIp, WiFi.localIP().toString().c_str(), sizeof(out.staIp));
  } else {
    out.staIp[0] = '\0';
  }
  out.wsClients = _wsCount;
  char dummyReply[8];
  uint32_t dummySeq = 0;
  groqAi.copyStatus(out.groqReady, out.groqBusy, out.groqStatus, sizeof(out.groqStatus),
                    dummyReply, sizeof(dummyReply), dummySeq);
}

String NetCockpit::buildStatusJson(const RobotSnapshot& s, bool compactForWs) {
  bool aiR = false, aiB = false;
  char aiSt[24] = {0}, aiRep[192] = {0};
  uint32_t aiId = 0;
  groqAi.copyStatus(aiR, aiB, aiSt, sizeof(aiSt), aiRep, sizeof(aiRep), aiId);

  String j;
  j.reserve(compactForWs ? 680 : 920);
  j = "{";
  j += "\"m\":"    + String((int)s.mode) + ",";
  j += "\"mood\":" + String((int)s.mood) + ",";
  j += "\"face\":" + String((int)s.face) + ",";
  j += "\"pg\":"   + String((int)s.oledPage) + ",";
  j += "\"fps\":"  + String(s.oledFps) + ",";
  j += "\"heap\":" + String((unsigned)(s.freeHeap / 1024)) + ",";
  j += "\"lc\":"   + String(s.leftCmd) + ",\"rc\":" + String(s.rightCmd) + ",";
  j += "\"gSc\":"  + String(s.gameScore) + ",\"gHi\":" + String(s.gameHighScore) + ",";
  j += "\"snt\":"  + String(s.sentryTriggers) + ",";
  j += "\"steps\":" + String(s.trainSteps) + ",";
  j += "\"why\":\"" + MemoryFs::jsonEscape(s.lastActionWhy) + "\",";
  j += "\"txt\":\"" + MemoryFs::jsonEscape(s.activeText) + "\",";
  j += "\"aiR\":"   + String(aiR ? 1 : 0) + ",";
  j += "\"aiB\":"   + String(aiB ? 1 : 0) + ",";
  j += "\"aiSt\":\""+ MemoryFs::jsonEscape(aiSt) + "\",";
  j += "\"aiId\":"  + String((unsigned long)aiId) + ",";
  j += "\"aiTxt\":\""+ MemoryFs::jsonEscape(aiRep) + "\",";

  j += "\"emo\":[";
  j += String(s.happiness, 2) + "," + String(s.curiosity, 2) + ",";
  j += String(s.energy, 2)    + "," + String(s.affection, 2) + ",";
  j += String(s.anger, 2)     + "," + String(s.fear, 2) + ",";
  j += String(s.boredom, 2)   + "," + String(s.loneliness, 2) + "],";

  j += "\"probs\":[";
  for (int i = 0; i < ACT_COUNT; i++) {
    j += String(s.actionProbs[i], 2);
    if (i + 1 < ACT_COUNT) j += ",";
  }
  j += "],";

  j += "\"ta\":[";
  for (int i = 0; i < TOUCH_COUNT; i++) {
    j += (s.touchActive[i] ? "1" : "0");
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "],\"tr\":[";
  for (int i = 0; i < TOUCH_COUNT; i++) {
    j += String(s.touchRaw[i]);
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "],\"ti\":[";
  for (int i = 0; i < TOUCH_COUNT; i++) {
    j += String(s.touchIntensity[i]);
    if (i + 1 < TOUCH_COUNT) j += ",";
  }
  j += "]";

  if (!compactForWs) {
    j += ",\"uptime\":" + String(s.uptimeMs);
    j += ",\"modeName\":\"" + String(modeToName(s.mode)) + "\"";
    j += ",\"moodName\":\"" + String(moodToName(s.mood)) + "\"";
    j += ",\"faceName\":\"" + String(faceToName(s.face)) + "\"";
    j += ",\"imu\":" + String(s.imuPresent ? "true" : "false");
    j += ",\"apIp\":\"" + WiFi.softAPIP().toString() + "\"";
    j += ",\"staIp\":\"" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("")) + "\"";
  }

  j += "}";
  return j;
}

void NetCockpit::handleWsCommand(const char* json) {
  char cmdName[24] = {0};
  if (!wsGetStr(json, "cmd", cmdName, sizeof(cmdName))) return;

  CommandMsg m;
  memset(&m, 0, sizeof(m));

  if (strcmp(cmdName, "drive") == 0) {
    m.type = CMD_DRIVE;
    m.i1 = wsGetInt(json, "x", 0);
    m.i2 = wsGetInt(json, "y", 0);
  } else if (strcmp(cmdName, "stop") == 0) {
    m.type = CMD_STOP;
  } else if (strcmp(cmdName, "say") == 0) {
    m.type = CMD_SAY;
    wsGetStr(json, "text", m.text, sizeof(m.text));
    m.i1 = wsGetInt(json, "ms", 3000);
    m.i2 = wsGetInt(json, "face", 255);
  } else if (strcmp(cmdName, "face") == 0) {
    m.type = CMD_SET_FACE;
    m.i1 = wsGetInt(json, "v", 0);
    m.i2 = wsGetInt(json, "ms", 2000);
  } else if (strcmp(cmdName, "mode") == 0) {
    m.type = CMD_SET_MODE;
    m.i1 = wsGetInt(json, "v", 0);
  } else if (strcmp(cmdName, "page") == 0) {
    m.type = CMD_SET_PAGE;
    m.i1 = wsGetInt(json, "v", 0);
  } else if (strcmp(cmdName, "reward") == 0) {
    m.type = CMD_REWARD;
    m.f1 = wsGetFloat(json, "f", 0.0f);
  } else if (strcmp(cmdName, "pet") == 0) {
    m.type = CMD_PET;
  } else if (strcmp(cmdName, "tickle") == 0) {
    m.type = CMD_TICKLE;
  } else if (strcmp(cmdName, "blink") == 0) {
    m.type = CMD_BLINK;
  } else if (strcmp(cmdName, "beep") == 0) {
    m.type = CMD_PLAY_SOUND;
    m.i1 = SND_CURIOUS;
  } else if (strcmp(cmdName, "rtttl") == 0) {
    m.type = CMD_PLAY_RTTTL;
    wsGetStr(json, "text", m.text, sizeof(m.text));
  } else if (strcmp(cmdName, "led") == 0) {
    m.type = CMD_LED_TOGGLE;
    m.i1 = wsGetInt(json, "v", 0);
  } else if (strcmp(cmdName, "cal") == 0) {
    m.type = CMD_CALIBRATE_TOUCH;
  } else if (strcmp(cmdName, "ask") == 0) {
    char q[160] = {0};
    wsGetStr(json, "text", q, sizeof(q));
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux); snap = gLatestSnap; portEXIT_CRITICAL(&gSnapMux);
    groqAi.enqueueChat(q, snap);
    return;
  } else if (strcmp(cmdName, "ai_macro") == 0) {
    char desc[160] = {0};
    wsGetStr(json, "text", desc, sizeof(desc));
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux); snap = gLatestSnap; portEXIT_CRITICAL(&gSnapMux);
    groqAi.enqueueMacroGen(desc, snap);
    return;
  } else {
    return;
  }
  sendCmd(m);
}

static bool performWsHandshake(WiFiClient& cli) {
  unsigned long deadline = millis() + 200;
  String key;
  bool isUpgrade = false;

  while (cli.connected() && millis() < deadline) {
    if (!cli.available()) { delay(1); continue; }
    String line = cli.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) break;
    if (line.startsWith("Upgrade:") || line.startsWith("upgrade:")) {
      if (line.indexOf("websocket") >= 0 || line.indexOf("Websocket") >= 0) isUpgrade = true;
    } else if (line.startsWith("Sec-WebSocket-Key:") || line.startsWith("sec-websocket-key:")) {
      int col = line.indexOf(':');
      if (col >= 0) {
        key = line.substring(col + 1);
        key.trim();
      }
    }
  }
  if (!isUpgrade || key.length() == 0) return false;

  String concat = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t sha[20];
  mbedtls_sha1((const unsigned char*)concat.c_str(), concat.length(), sha);
  String accept = base64::encode(sha, 20);

  cli.print("HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + accept + "\r\n\r\n");
  return true;
}

void NetCockpit::pollWebSockets(unsigned long now) {
  (void)now;
  // Accept new incoming WebSocket connections
  WiFiClient incoming = wsServer.accept();
  if (incoming) {
    incoming.setTimeout(150);
    if (performWsHandshake(incoming)) {
      bool placed = false;
      for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (!wsClients[i] || !wsClients[i].connected()) {
          if (wsClients[i]) wsClients[i].stop();
          wsClients[i] = incoming;
          wsClients[i].setNoDelay(true);
          placed = true;
          break;
        }
      }
      if (!placed) incoming.stop();
    } else {
      incoming.stop();
    }
  }

  uint8_t activeCnt = 0;
  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    WiFiClient& c = wsClients[i];
    if (!c || !c.connected()) {
      if (c) c.stop();
      continue;
    }
    activeCnt++;

    while (c.available() >= 2) {
      uint8_t b0 = c.read();
      uint8_t b1 = c.read();
      uint8_t opcode = b0 & 0x0F;
      bool masked = (b1 & 0x80) != 0;
      uint16_t len = b1 & 0x7F;

      if (len == 126) {
        if (c.available() < 2) break;
        len = ((uint16_t)c.read() << 8) | c.read();
      } else if (len == 127 || len > 512) {
        c.stop();
        break;
      }

      uint8_t mask[4] = {0, 0, 0, 0};
      if (masked) {
        if (c.available() < 4) break;
        c.readBytes(mask, 4);
      }

      char payload[513];
      if (len > 0) {
        size_t got = c.readBytes((uint8_t*)payload, len);
        if (got != len) { c.stop(); break; }
        if (masked) {
          for (uint16_t k = 0; k < len; k++) payload[k] ^= mask[k & 3];
        }
      }
      payload[len] = '\0';

      if (opcode == 0x8) { // Close
        c.stop();
        break;
      } else if (opcode == 0x9) { // Ping -> Pong
        uint8_t pong[2] = { 0x8A, 0x00 };
        c.write(pong, 2);
      } else if (opcode == 0x1 && len > 0) { // Text
        handleWsCommand(payload);
      }
    }
  }
  _wsCount = activeCnt;
}

void NetCockpit::broadcastTelemetry(const RobotSnapshot& snap) {
  if (_wsCount == 0) return;
  String json = buildStatusJson(snap, true);
  size_t len = json.length();
  uint8_t hdr[4];
  size_t hLen = 0;
  hdr[0] = 0x81; // FIN + text frame
  if (len <= 125) {
    hdr[1] = (uint8_t)len;
    hLen = 2;
  } else {
    hdr[1] = 126;
    hdr[2] = (uint8_t)(len >> 8);
    hdr[3] = (uint8_t)(len & 0xFF);
    hLen = 4;
  }

  for (int i = 0; i < MAX_WS_CLIENTS; i++) {
    WiFiClient& c = wsClients[i];
    if (c && c.connected()) {
      c.write(hdr, hLen);
      c.write((const uint8_t*)json.c_str(), len);
    }
  }
}

void NetCockpit::setupRoutes() {
  httpServer.on("/", HTTP_GET, []() {
    httpServer.send_P(200, "text/html", WEB_COCKPIT_HTML);
  });

  // Captive portal auto-detection endpoints
  auto portalRedirect = []() {
    httpServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
    httpServer.send(302, "text/plain", "");
  };
  httpServer.on("/generate_204", portalRedirect);
  httpServer.on("/hotspot-detect.html", portalRedirect);
  httpServer.on("/ncsi.txt", portalRedirect);
  httpServer.onNotFound([]() {
    httpServer.send_P(200, "text/html", WEB_COCKPIT_HTML);
  });

  httpServer.on("/status", HTTP_GET, [this]() {
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux);
    snap = gLatestSnap;
    portEXIT_CRITICAL(&gSnapMux);
    httpServer.send(200, "application/json", buildStatusJson(snap, false));
  });

  // ---- v1 & backward-compatible action endpoints ----
  httpServer.on("/api/drive", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_DRIVE;
    m.i1 = httpServer.hasArg("x") ? httpServer.arg("x").toInt() : 0;
    m.i2 = httpServer.hasArg("y") ? httpServer.arg("y").toInt() : 0;
    sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/stop", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_STOP; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/pet", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_PET; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/tickle", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_TICKLE; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/blink", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_BLINK; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/beep", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_PLAY_SOUND; m.i1 = SND_CURIOUS; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/calibrate", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_CALIBRATE_TOUCH; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/buzzer/toggle", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_BUZZER_TOGGLE; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/led/d2/toggle", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_LED_TOGGLE; m.i1 = 0; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/led/d12/toggle", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_LED_TOGGLE; m.i1 = 1; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/memory/reset", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_RESET_BRAIN; sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  // Legacy /api/face/<name> route compatibility
  static const struct { const char* path; FaceExpr expr; } kFaceRoutes[] = {
    { "/api/face/happy",      FACE_HAPPY },
    { "/api/face/angry",      FACE_ANGRY },
    { "/api/face/surprised",  FACE_SURPRISED },
    { "/api/face/sad",        FACE_SAD },
    { "/api/face/love",       FACE_LOVE },
    { "/api/face/scared",     FACE_SCARED },
    { "/api/face/suspicious", FACE_SUSPICIOUS },
    { "/api/face/excited",    FACE_EXCITED },
    { "/api/face/wink",       FACE_WINK },
    { "/api/face/sleepy",     FACE_SLEEPY },
    { "/api/face/cool",       FACE_COOL },
    { "/api/face/cute",       FACE_CUTE }
  };
  for (const auto& r : kFaceRoutes) {
    FaceExpr fe = r.expr;
    httpServer.on(r.path, HTTP_GET, [this, fe]() {
      CommandMsg m{}; m.type = CMD_SET_FACE; m.i1 = fe; m.i2 = 2000;
      sendCmd(m);
      httpServer.send(200, "text/plain", "OK");
    });
  }

  // ---- v1 Rich REST API ----
  httpServer.on("/api/v1/say", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_SAY;
    if (httpServer.hasArg("text")) strlcpy(m.text, httpServer.arg("text").c_str(), sizeof(m.text));
    m.i1 = httpServer.hasArg("ms") ? httpServer.arg("ms").toInt() : 3200;
    m.i2 = httpServer.hasArg("face") ? httpServer.arg("face").toInt() : 255;
    sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/v1/mode", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_SET_MODE;
    m.i1 = httpServer.hasArg("m") ? httpServer.arg("m").toInt() : 0;
    sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/v1/reward", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_REWARD;
    m.f1 = httpServer.hasArg("r") ? httpServer.arg("r").toFloat() : 1.0f;
    sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/v1/config", HTTP_GET, [this]() {
    if (!_cfg) { httpServer.send(500, "text/plain", "No config"); return; }
    httpServer.send(200, "application/json", memoryFs.serializeConfigJson(*_cfg, true));
  });

  httpServer.on("/api/v1/config", HTTP_POST, [this]() {
    if (!_cfg || !httpServer.hasArg("plain")) {
      httpServer.send(400, "text/plain", "Bad body");
      return;
    }
    char oldSsid[33], oldPass[65];
    strlcpy(oldSsid, _cfg->staSsid, sizeof(oldSsid));
    strlcpy(oldPass, _cfg->staPass, sizeof(oldPass));

    memoryFs.applyConfigJson(httpServer.arg("plain"), *_cfg);
    memoryFs.saveConfig(*_cfg);

    if (strcmp(oldSsid, _cfg->staSsid) != 0 || strcmp(oldPass, _cfg->staPass) != 0) {
      reconnectSta();
    }
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/v1/macros", HTTP_GET, []() {
    String names[MAX_MACRO_LIST];
    int n = memoryFs.listMacros(names, MAX_MACRO_LIST);
    String j = "{\"macros\":[";
    for (int i = 0; i < n; i++) {
      j += "\"" + MemoryFs::jsonEscape(names[i].c_str()) + "\"";
      if (i + 1 < n) j += ",";
    }
    j += "]}";
    httpServer.send(200, "application/json", j);
  });

  httpServer.on("/api/v1/macros", HTTP_POST, []() {
    if (!httpServer.hasArg("plain")) { httpServer.send(400, "text/plain", "No body"); return; }
    MacroDef def;
    if (!memoryFs.parseMacroJson(httpServer.arg("plain"), def)) {
      httpServer.send(400, "text/plain", "Invalid macro JSON");
      return;
    }
    if (memoryFs.saveMacro(def)) {
      String names[8]; int cnt = memoryFs.listMacros(names, 8);
      oledUi.setMacroNames(names, cnt);
      httpServer.send(200, "application/json", "{\"ok\":true}");
    } else {
      httpServer.send(500, "text/plain", "Save failed");
    }
  });

  httpServer.on("/api/v1/macros", HTTP_DELETE, []() {
    if (!httpServer.hasArg("name")) { httpServer.send(400, "text/plain", "Missing name"); return; }
    memoryFs.deleteMacro(httpServer.arg("name").c_str());
    String names[8]; int cnt = memoryFs.listMacros(names, 8);
    oledUi.setMacroNames(names, cnt);
    httpServer.send(200, "application/json", "{\"ok\":true}");
  });

  httpServer.on("/api/v1/ai/ask", HTTP_GET, []() {
    String q = httpServer.hasArg("q") ? httpServer.arg("q") : "";
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux); snap = gLatestSnap; portEXIT_CRITICAL(&gSnapMux);
    bool ok = groqAi.enqueueChat(q.c_str(), snap);
    httpServer.send(ok ? 200 : 400, "application/json", ok ? "{\"queued\":true}" : "{\"queued\":false}");
  });

  httpServer.on("/api/v1/ai/macro", HTTP_GET, []() {
    String d = httpServer.hasArg("desc") ? httpServer.arg("desc") : "";
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux); snap = gLatestSnap; portEXIT_CRITICAL(&gSnapMux);
    bool ok = groqAi.enqueueMacroGen(d.c_str(), snap);
    httpServer.send(ok ? 200 : 400, "application/json", ok ? "{\"queued\":true}" : "{\"queued\":false}");
  });

  httpServer.on("/api/v1/macro/run", HTTP_GET, [this]() {
    CommandMsg m{}; m.type = CMD_RUN_MACRO;
    if (httpServer.hasArg("name")) strlcpy(m.text, httpServer.arg("name").c_str(), sizeof(m.text));
    m.i1 = httpServer.hasArg("loop") ? httpServer.arg("loop").toInt() : 0;
    sendCmd(m);
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/v1/journal", HTTP_GET, []() {
    httpServer.send(200, "text/plain", memoryFs.readJournalTail(4096));
  });

  httpServer.on("/api/v1/journal", HTTP_DELETE, []() {
    memoryFs.clearJournal();
    httpServer.send(200, "text/plain", "OK");
  });

  httpServer.on("/api/v1/export", HTTP_GET, [this]() {
    RobotSnapshot snap;
    portENTER_CRITICAL(&gSnapMux);
    snap = gLatestSnap;
    portEXIT_CRITICAL(&gSnapMux);
    const BrainBlob& b = brain.getBlob();

    String j = "{";
    j += "\"fw\":\"NobyOS 2.0\",";
    j += "\"status\":" + buildStatusJson(snap, false) + ",";
    j += "\"weights\":[";
    for (int a = 0; a < ACT_COUNT; a++) {
      j += "[";
      for (int c = 0; c < BRAIN_CTX_DIM; c++) {
        j += String(b.weights[a][c], 4);
        if (c + 1 < BRAIN_CTX_DIM) j += ",";
      }
      j += "]";
      if (a + 1 < ACT_COUNT) j += ",";
    }
    j += "]}";
    httpServer.sendHeader("Content-Disposition", "attachment; filename=noby-brain-export.json");
    httpServer.send(200, "application/json", j);
  });

  // Web OTA Firmware Upload
  httpServer.on("/api/v1/ota", HTTP_POST, []() {
    bool ok = !Update.hasError();
    httpServer.send(ok ? 200 : 500, "text/plain", ok ? "OTA OK! Rebooting..." : "OTA Failed");
    if (ok) { delay(350); ESP.restart(); }
  }, [this]() {
    HTTPUpload& up = httpServer.upload();
    if (up.status == UPLOAD_FILE_START) {
      CommandMsg stp{}; stp.type = CMD_STOP; sendCmd(stp);
      Serial.printf("[OTA] Receiving %s...\n", up.filename.c_str());
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_END) {
      if (Update.end(true)) Serial.printf("[OTA] Complete (%u bytes)\n", up.totalSize);
      else Update.printError(Serial);
    }
  });
}

void NetCockpit::tick(unsigned long now, const RobotSnapshot& snap) {
  portENTER_CRITICAL(&gSnapMux);
  gLatestSnap = snap;
  portEXIT_CRITICAL(&gSnapMux);

  dnsServer.processNextRequest();
  httpServer.handleClient();
  pollWebSockets(now);

  if (now - _lastTeleMs >= TELEMETRY_TICK_MS) {
    _lastTeleMs = now;
    broadcastTelemetry(snap);
  }

  if (_staConnecting && now - _lastStaCheckMs >= 1000UL) {
    _lastStaCheckMs = now;
    if (WiFi.status() == WL_CONNECTED) {
      _staConnecting = false;
      Serial.printf("[NET] STA Connected! IP: %s (http://%s.local)\n",
                    WiFi.localIP().toString().c_str(), MDNS_HOSTNAME);
    }
  }
}
