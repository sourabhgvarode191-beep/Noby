#include "groq_ai.h"
#include "memory_fs.h"
#include "motion_engine.h"
#include "oled_ui.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <string.h>

GroqAi groqAi;

static portMUX_TYPE gAiMux = portMUX_INITIALIZER_UNLOCKED;

// ---- Helpers: safe JSON extraction & enum mapping ----
static bool extractOpenAiContent(const String& resp, String& out) {
  int ch = resp.indexOf("\"choices\"");
  if (ch < 0) return false;
  int msg = resp.indexOf("\"message\"", ch);
  if (msg < 0) return false;
  int cnt = resp.indexOf("\"content\"", msg);
  if (cnt < 0) return false;
  int colon = resp.indexOf(':', cnt + 9);
  if (colon < 0) return false;
  int q = colon + 1;
  while (q < (int)resp.length() && (resp[q] == ' ' || resp[q] == '\t' || resp[q] == '\n' || resp[q] == '\r')) q++;
  if (q >= (int)resp.length() || resp[q] != '"') return false;
  q++;

  out = "";
  out.reserve(384);
  while (q < (int)resp.length()) {
    char c = resp[q++];
    if (c == '"') break;
    if (c == '\\' && q < (int)resp.length()) {
      char esc = resp[q++];
      if (esc == 'n') out += '\n';
      else if (esc == 'r') out += ' ';
      else if (esc == 't') out += ' ';
      else if (esc == 'u' && q + 4 <= (int)resp.length()) { q += 4; out += ' '; }
      else out += esc;
    } else {
      out += c;
    }
  }

  // Strip optional <think>...</think> if a reasoning model emits one
  int thEnd = out.indexOf("</think>");
  if (thEnd >= 0) out = out.substring(thEnd + 8);
  int jStart = out.indexOf('{');
  int jEnd   = out.lastIndexOf('}');
  if (jStart >= 0 && jEnd > jStart) {
    out = out.substring(jStart, jEnd + 1);
  }
  return out.length() > 2;
}

static bool extractJsonFieldStr(const String& s, const char* key, char* out, size_t maxLen) {
  String pat = String("\"") + key + "\"";
  int p = s.indexOf(pat);
  if (p < 0) return false;
  p += pat.length();
  while (p < (int)s.length() && (s[p] == ' ' || s[p] == ':')) p++;
  if (p >= (int)s.length() || s[p] != '"') return false;
  p++;
  size_t w = 0;
  while (p < (int)s.length() && s[p] != '"') {
    char c = s[p++];
    if (c == '\\' && p < (int)s.length()) {
      char esc = s[p++];
      if (esc == 'n') c = ' ';
      else c = esc;
    }
    if (w + 1 < maxLen) out[w++] = c;
  }
  out[w] = '\0';
  return w > 0;
}

static FaceExpr mapFaceName(const char* name) {
  if (!name || !name[0]) return FACE_COUNT;
  for (int i = 0; i < FACE_COUNT; i++) {
    if (strcasecmp(name, faceToName((FaceExpr)i)) == 0) return (FaceExpr)i;
  }
  return FACE_COUNT;
}

static SoundId mapSoundName(const char* name) {
  if (!name || !name[0]) return SND_NONE;
  if (strcasecmp(name, "happy")     == 0) return SND_HAPPY;
  if (strcasecmp(name, "love")      == 0) return SND_LOVE;
  if (strcasecmp(name, "curious")   == 0) return SND_CURIOUS;
  if (strcasecmp(name, "playful")   == 0) return SND_PLAYFUL;
  if (strcasecmp(name, "surprised") == 0) return SND_SURPRISED;
  if (strcasecmp(name, "angry")     == 0) return SND_ANGRY;
  if (strcasecmp(name, "scared")    == 0) return SND_SCARED;
  if (strcasecmp(name, "sad")       == 0) return SND_SAD;
  if (strcasecmp(name, "sleepy")    == 0) return SND_SLEEPY;
  if (strcasecmp(name, "alarm")     == 0) return SND_ALARM;
  if (strcasecmp(name, "wake")      == 0) return SND_WAKE;
  return SND_NONE;
}

static BuiltinSeq mapSeqName(const char* name) {
  if (!name || !name[0]) return SEQ_NONE;
  if (strcasecmp(name, "wiggle")   == 0) return SEQ_WIGGLE;
  if (strcasecmp(name, "dance")    == 0) return SEQ_DANCE;
  if (strcasecmp(name, "peek")     == 0) return SEQ_CURIOUS_SCAN;
  if (strcasecmp(name, "nudge")    == 0) return SEQ_NUDGE;
  if (strcasecmp(name, "spin")     == 0) return SEQ_SPIN;
  if (strcasecmp(name, "purr")     == 0) return SEQ_PURR;
  if (strcasecmp(name, "retreat")  == 0) return SEQ_RETREAT;
  if (strcasecmp(name, "shake_no") == 0) return SEQ_SHAKE_NO;
  if (strcasecmp(name, "explore")  == 0) return SEQ_EXPLORE_ARC;
  return SEQ_NONE;
}

void GroqAi::begin(RobotConfig* cfg, QueueHandle_t cmdQueue) {
  _cfg  = cfg;
  _cmdQ = cmdQueue;
  _aiQ  = xQueueCreate(4, sizeof(AiRequest));
  memset(_histUser, 0, sizeof(_histUser));
  memset(_histAsst, 0, sizeof(_histAsst));
  _histCount = 0;

  xTaskCreatePinnedToCore(
    workerEntry,
    "GroqAI",
    10240,
    this,
    1,
    nullptr,
    0   // Core 0: zero interference with Core 1 motors/touch/OLED
  );
  Serial.println("[AI] Groq worker ready (active when Wi-Fi STA online)");
}

bool GroqAi::isReady() const {
  return _cfg && _cfg->groqEnabled && _cfg->groqApiKey[0] && (WiFi.status() == WL_CONNECTED);
}

void GroqAi::setStatus(const char* st, const char* reply) {
  portENTER_CRITICAL(&gAiMux);
  strlcpy(_status, st, sizeof(_status));
  if (reply && reply[0]) {
    strlcpy(_lastReply, reply, sizeof(_lastReply));
    _replySeq++;
  }
  portEXIT_CRITICAL(&gAiMux);
}

void GroqAi::copyStatus(bool& ready, bool& busy, char* statusOut, size_t sLen,
                        char* replyOut, size_t rLen, uint32_t& replySeq) const {
  ready = isReady();
  busy  = _busy;
  portENTER_CRITICAL(&gAiMux);
  if (!ready && !_busy) {
    strlcpy(statusOut, "No STA Wi-Fi", sLen);
  } else if (ready && !_busy && (strcmp(_status, "Offline") == 0 || strcmp(_status, "No STA Wi-Fi") == 0)) {
    strlcpy(statusOut, "Ready", sLen);
  } else {
    strlcpy(statusOut, _status, sLen);
  }
  strlcpy(replyOut, _lastReply, rLen);
  replySeq = _replySeq;
  portEXIT_CRITICAL(&gAiMux);
}

void GroqAi::sendCmd(const CommandMsg& cmd) {
  if (_cmdQ) xQueueSend(_cmdQ, &cmd, 0);
}

void GroqAi::recordChatTurn(const char* userMsg, const char* asstMsg) {
  if (!userMsg || !asstMsg) return;
  if (_histCount < HIST_TURNS) {
    strlcpy(_histUser[_histCount], userMsg, 140);
    strlcpy(_histAsst[_histCount], asstMsg, 140);
    _histCount++;
  } else {
    for (int i = 0; i < HIST_TURNS - 1; i++) {
      strcpy(_histUser[i], _histUser[i + 1]);
      strcpy(_histAsst[i], _histAsst[i + 1]);
    }
    strlcpy(_histUser[HIST_TURNS - 1], userMsg, 140);
    strlcpy(_histAsst[HIST_TURNS - 1], asstMsg, 140);
  }
}

static void fillSnapContext(AiRequest& req, const RobotSnapshot& snap) {
  strlcpy(req.mood, moodToName(snap.mood), sizeof(req.mood));
  strlcpy(req.mode, modeToName(snap.mode), sizeof(req.mode));
  req.hapPct = (uint8_t)(snap.happiness * 100.0f);
  req.curPct = (uint8_t)(snap.curiosity * 100.0f);
  req.engPct = (uint8_t)(snap.energy * 100.0f);
  req.angPct = (uint8_t)(snap.anger * 100.0f);
}

bool GroqAi::enqueueChat(const char* prompt, const RobotSnapshot& snap) {
  if (!_aiQ || !prompt || !prompt[0]) return false;
  if (!isReady()) {
    setStatus("No STA Wi-Fi", "Connect Noby to home Wi-Fi in Setup to use Groq AI.");
    return false;
  }
  AiRequest req{};
  req.type = AI_REQ_CHAT;
  strlcpy(req.prompt, prompt, sizeof(req.prompt));
  fillSnapContext(req, snap);
  return xQueueSend(_aiQ, &req, 0) == pdTRUE;
}

bool GroqAi::enqueueThought(const char* triggerEvent, const RobotSnapshot& snap) {
  if (!_aiQ || !isReady() || _busy) return false;
  unsigned long now = millis();
  if (now - _lastThoughtReqMs < 25000UL) return false;
  if (ESP.getFreeHeap() < 85000) return false;
  _lastThoughtReqMs = now;

  AiRequest req{};
  req.type = AI_REQ_THOUGHT;
  strlcpy(req.prompt, triggerEvent ? triggerEvent : "idle reflection", sizeof(req.prompt));
  fillSnapContext(req, snap);
  return xQueueSend(_aiQ, &req, 0) == pdTRUE;
}

bool GroqAi::enqueueMacroGen(const char* description, const RobotSnapshot& snap) {
  if (!_aiQ || !description || !description[0]) return false;
  if (!isReady()) {
    setStatus("No STA Wi-Fi", "Connect Noby to home Wi-Fi to generate AI macros.");
    return false;
  }
  AiRequest req{};
  req.type = AI_REQ_MACRO;
  strlcpy(req.prompt, description, sizeof(req.prompt));
  fillSnapContext(req, snap);
  return xQueueSend(_aiQ, &req, 0) == pdTRUE;
}

void GroqAi::workerEntry(void* param) {
  ((GroqAi*)param)->workerLoop();
}

void GroqAi::workerLoop() {
  AiRequest req;
  for (;;) {
    if (xQueueReceive(_aiQ, &req, pdMS_TO_TICKS(500)) == pdTRUE) {
      if (isReady() && ESP.getFreeHeap() >= 78000) {
        _busy = true;
        setStatus("Thinking...");
        processRequest(req);
        _busy = false;
      } else {
        setStatus(isReady() ? "Low heap" : "No STA Wi-Fi");
      }
    }
  }
}

bool GroqAi::callGroqApi(const String& payload, String& contentOut, int& httpCodeOut) {
  NetworkClientSecure client;
  client.setInsecure(); // Works without RTC/NTP clock dependency

  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(9000);
  if (!http.begin(client, GROQ_API_URL)) {
    httpCodeOut = -1;
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + _cfg->groqApiKey);

  httpCodeOut = http.POST(payload);
  bool ok = false;
  if (httpCodeOut == 200) {
    String resp = http.getString();
    ok = extractOpenAiContent(resp, contentOut);
  }
  http.end();
  client.stop();
  return ok;
}

void GroqAi::handleChatOrThoughtResult(const AiRequest& req, const String& innerJson, unsigned long latencyMs) {
  char sayBuf[56]   = {0};
  char replyBuf[190]= {0};
  char faceBuf[20]  = {0};
  char actBuf[20]   = {0};
  char sndBuf[20]   = {0};

  extractJsonFieldStr(innerJson, "say",   sayBuf,   sizeof(sayBuf));
  extractJsonFieldStr(innerJson, "reply", replyBuf, sizeof(replyBuf));
  extractJsonFieldStr(innerJson, "face",  faceBuf,  sizeof(faceBuf));
  extractJsonFieldStr(innerJson, "act",   actBuf,   sizeof(actBuf));
  extractJsonFieldStr(innerJson, "sound", sndBuf,   sizeof(sndBuf));

  if (!sayBuf[0] && replyBuf[0]) strlcpy(sayBuf, replyBuf, sizeof(sayBuf));
  if (!replyBuf[0] && sayBuf[0]) strlcpy(replyBuf, sayBuf, sizeof(replyBuf));

  FaceExpr fe = mapFaceName(faceBuf);
  SoundId  sd = mapSoundName(sndBuf);
  BuiltinSeq sq = mapSeqName(actBuf);

  if (sayBuf[0]) {
    CommandMsg m{};
    m.type = CMD_SAY;
    strlcpy(m.text, sayBuf, sizeof(m.text));
    m.i1 = 3800;
    m.i2 = (fe < FACE_COUNT) ? (int)fe : 255;
    sendCmd(m);
  } else if (fe < FACE_COUNT) {
    CommandMsg m{};
    m.type = CMD_SET_FACE;
    m.i1 = fe;
    m.i2 = 2500;
    sendCmd(m);
  }

  if (sd != SND_NONE) {
    CommandMsg m{}; m.type = CMD_PLAY_SOUND; m.i1 = sd; sendCmd(m);
  }
  if (strcasecmp(actBuf, "stop") == 0) {
    CommandMsg m{}; m.type = CMD_STOP; sendCmd(m);
  } else if (sq != SEQ_NONE) {
    CommandMsg m{}; m.type = CMD_BUILTIN_SEQ; m.i1 = sq; sendCmd(m);
  }

  if (req.type == AI_REQ_CHAT && replyBuf[0]) {
    recordChatTurn(req.prompt, replyBuf);
    memoryFs.appendJournal("ai_chat", replyBuf);
    Serial.printf("[AI] (%lums) Noby: %s\n", latencyMs, replyBuf);
  } else if (sayBuf[0]) {
    memoryFs.appendJournal("ai_thought", sayBuf);
    Serial.printf("[AI] (%lums) Thought: %s\n", latencyMs, sayBuf);
  }

  char st[24];
  snprintf(st, sizeof(st), "OK (%lums)", latencyMs);
  setStatus(st, replyBuf[0] ? replyBuf : sayBuf);
}

void GroqAi::handleMacroGenResult(const String& innerJson, unsigned long latencyMs) {
  MacroDef def;
  if (!memoryFs.parseMacroJson(innerJson, def) || def.stepCount == 0) {
    setStatus("Bad macro JSON", "AI returned invalid choreography.");
    return;
  }
  if (memoryFs.saveMacro(def)) {
    String names[8];
    int cnt = memoryFs.listMacros(names, 8);
    oledUi.setMacroNames(names, cnt);

    CommandMsg m{}; m.type = CMD_RUN_MACRO;
    strlcpy(m.text, def.name, sizeof(m.text));
    sendCmd(m);

    char msg[48];
    snprintf(msg, sizeof(msg), "AI Macro '%s' (%u steps)", def.name, def.stepCount);
    setStatus("Macro OK", msg);
    memoryFs.appendJournal("ai_macro", msg);
    Serial.printf("[AI] (%lums) Generated %s\n", latencyMs, msg);
  } else {
    setStatus("FS save err", "Failed to save AI macro.");
  }
}

void GroqAi::processRequest(const AiRequest& req) {
  const char* model = (_cfg && _cfg->groqModel[0]) ? _cfg->groqModel : DEFAULT_GROQ_MODEL;
  String payload;
  payload.reserve(2048);

  payload  = "{\"model\":\"" + MemoryFs::jsonEscape(model) + "\",";
  payload += "\"reasoning_effort\":\"none\",";
  payload += "\"response_format\":{\"type\":\"json_object\"},";
  payload += "\"temperature\":0.7,";
  payload += String("\"max_tokens\":") + (req.type == AI_REQ_MACRO ? "360" : "190") + ",";
  payload += "\"messages\":[";

  if (req.type == AI_REQ_MACRO) {
    payload += "{\"role\":\"system\",\"content\":\"You program a 2-wheel ESP32 robot named Noby. Reply ONLY JSON: {\\\"name\\\":\\\"short_slug\\\",\\\"loop\\\":false,\\\"steps\\\":[{\\\"l\\\":-100..100,\\\"r\\\":-100..100,\\\"ms\\\":120..1200,\\\"f\\\":0..17,\\\"s\\\":0..21,\\\"led\\\":0..7,\\\"t\\\":\\\"max 18 char OLED text\\\"}]}. Use 3-7 expressive steps. Faces: 0=neutral,1=happy,2=angry,3=sad,4=surprised,6=love,7=wink,9=cool,10=cute,14=excited. Sounds: 0=none,2=happy,3=love,4=curious,5=playful,6=surprised. LEDs: 1=breath,2=heart,3=sparkle,5=alert.\"},";
    payload += "{\"role\":\"user\",\"content\":\"" + MemoryFs::jsonEscape(req.prompt) + "\"}";
  } else {
    char sysCtx[640];
    snprintf(sysCtx, sizeof(sysCtx),
      "You are Noby, a cute physical 2-wheel ESP32 companion robot with a 128x64 OLED, buzzer, and 4 touch pads. "
      "Live state: mode=%s mood=%s hap=%u%% cur=%u%% eng=%u%% ang=%u%%. "
      "Reply ONLY valid JSON: {\\\"say\\\":\\\"crisp OLED line <=36 chars\\\",\\\"reply\\\":\\\"friendly answer <=140 chars\\\",\\\"face\\\":\\\"neutral|happy|angry|sad|surprised|love|wink|sleepy|cool|cute|scared|suspicious|excited|pout|awake|alert\\\",\\\"act\\\":\\\"none|nudge|spin|dance|wiggle|peek|purr|retreat|shake_no|explore|stop\\\",\\\"sound\\\":\\\"none|happy|love|curious|playful|surprised|angry|scared|sad|sleepy\\\"}.",
      req.mode, req.mood, req.hapPct, req.curPct, req.engPct, req.angPct);

    payload += "{\"role\":\"system\",\"content\":\"" + MemoryFs::jsonEscape(sysCtx) + "\"},";

    if (req.type == AI_REQ_CHAT) {
      for (int i = 0; i < _histCount; i++) {
        payload += "{\"role\":\"user\",\"content\":\"" + MemoryFs::jsonEscape(_histUser[i]) + "\"},";
        payload += "{\"role\":\"assistant\",\"content\":\"" + MemoryFs::jsonEscape(_histAsst[i]) + "\"},";
      }
      payload += "{\"role\":\"user\",\"content\":\"" + MemoryFs::jsonEscape(req.prompt) + "\"}";
    } else {
      char thPrompt[256];
      snprintf(thPrompt, sizeof(thPrompt), "Event: %s. Express a brief spontaneous inner thought and small reaction.", req.prompt);
      payload += "{\"role\":\"user\",\"content\":\"" + MemoryFs::jsonEscape(thPrompt) + "\"}";
    }
  }
  payload += "]}";

  unsigned long t0 = millis();
  String content;
  int httpCode = 0;
  bool ok = callGroqApi(payload, content, httpCode);
  unsigned long dt = millis() - t0;

  if (!ok) {
    char err[24];
    snprintf(err, sizeof(err), "Err HTTP %d", httpCode);
    setStatus(err);
    Serial.printf("[AI] Request failed: %s\n", err);
    return;
  }

  if (req.type == AI_REQ_MACRO) handleMacroGenResult(content, dt);
  else handleChatOrThoughtResult(req, content, dt);
}
