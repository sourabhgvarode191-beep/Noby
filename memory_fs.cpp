#include "memory_fs.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

MemoryFs memoryFs;
static SemaphoreHandle_t fsMutex = nullptr;

struct FsLock {
  FsLock()  { if (fsMutex) xSemaphoreTake(fsMutex, portMAX_DELAY); }
  ~FsLock() { if (fsMutex) xSemaphoreGive(fsMutex); }
};

// ---- Tiny dependency-free JSON scanning helpers (quote-aware) ----
static bool jsonFindKey(const String& s, const char* key, int& valStart) {
  String pat = String("\"") + key + "\"";
  int n = (int)s.length();
  bool inStr = false;
  for (int i = 0; i < n; i++) {
    char c = s[i];
    if (c == '\\' && inStr) { i++; continue; }
    if (c == '"') {
      if (!inStr && s.startsWith(pat.c_str(), i)) {
        int p = i + (int)pat.length();
        while (p < n && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
        if (p < n && s[p] == ':') {
          p++;
          while (p < n && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
          valStart = p;
          return p < n;
        }
      }
      inStr = !inStr;
    }
  }
  return false;
}

static bool jsonGetString(const String& s, const char* key, char* out, size_t outLen) {
  int p = 0;
  if (!jsonFindKey(s, key, p) || s[p] != '"') return false;
  p++;
  size_t w = 0;
  while (p < (int)s.length() && s[p] != '"') {
    char c = s[p++];
    if (c == '\\' && p < (int)s.length()) {
      char esc = s[p++];
      if (esc == 'n') c = '\n';
      else if (esc == 't') c = '\t';
      else c = esc;
    }
    if (w + 1 < outLen) out[w++] = c;
  }
  out[w] = '\0';
  return true;
}

static bool jsonGetInt(const String& s, const char* key, int& out) {
  int p = 0;
  if (!jsonFindKey(s, key, p)) return false;
  if (s[p] != '-' && (s[p] < '0' || s[p] > '9')) return false;
  out = atoi(s.c_str() + p);
  return true;
}

static bool jsonGetBool(const String& s, const char* key, bool& out) {
  int p = 0;
  if (!jsonFindKey(s, key, p)) return false;
  if (s.startsWith("true", p))  { out = true;  return true; }
  if (s.startsWith("false", p)) { out = false; return true; }
  if (s[p] == '1') { out = true;  return true; }
  if (s[p] == '0') { out = false; return true; }
  return false;
}

String MemoryFs::jsonEscape(const char* s) {
  String out;
  if (!s) return out;
  while (*s) {
    char c = *s++;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += ' ';
    else if ((uint8_t)c >= 32) out += c;
  }
  return out;
}

void MemoryFs::sanitizeName(const char* in, char* out, size_t outSize) {
  size_t w = 0;
  if (in) {
    while (*in && w + 1 < outSize) {
      char c = *in++;
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-') {
        out[w++] = (c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c;
      } else if (c == ' ' && w > 0 && out[w - 1] != '_') {
        out[w++] = '_';
      }
    }
  }
  if (w == 0 && outSize > 6) {
    strcpy(out, "macro");
    return;
  }
  out[w] = '\0';
}

String MemoryFs::macroPath(const char* name) {
  char clean[24];
  sanitizeName(name, clean, sizeof(clean));
  return String(DIR_MACROS) + "/" + clean + ".json";
}

uint16_t MemoryFs::calcCrc16(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) {
      crc = (crc & 1) ? ((crc >> 1) ^ 0xA001) : (crc >> 1);
    }
  }
  return crc;
}

bool MemoryFs::begin() {
  if (!fsMutex) fsMutex = xSemaphoreCreateMutex();
  FsLock lock;
  _mounted = LittleFS.begin(true);
  if (!_mounted) {
    Serial.println("[FS] LittleFS mount failed!");
    return false;
  }
  if (!LittleFS.exists(DIR_MACROS)) {
    LittleFS.mkdir(DIR_MACROS);
  }
  Serial.printf("[FS] LittleFS OK (%u / %u bytes used)\n",
                (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  return true;
}

void MemoryFs::loadDefaultConfig(RobotConfig& cfg) {
  memset(&cfg, 0, sizeof(cfg));
  strlcpy(cfg.robotName, DEFAULT_ROBOT_NAME, sizeof(cfg.robotName));
  strlcpy(cfg.apSsid,    DEFAULT_AP_SSID,    sizeof(cfg.apSsid));
  strlcpy(cfg.apPass,    DEFAULT_AP_PASS,    sizeof(cfg.apPass));
  cfg.staSsid[0] = '\0';
  cfg.staPass[0] = '\0';
  cfg.invertMotors   = true;
  cfg.motorMinPwmA   = 65;
  cfg.motorMinPwmB   = 65;
  cfg.motorTrimA     = 0;
  cfg.motorTrimB     = 0;
  cfg.maxSpeedPct    = 95;
  cfg.buzzerEnabled  = true;
  cfg.buzzerVolume   = 75;
  cfg.hudEnabled     = true;
  cfg.screensaverMin  = 6;
  cfg.touchSensPct    = 76;
  cfg.autoExplore     = true;
  cfg.groqEnabled     = true;
  cfg.groqAutoThought = true;
  strlcpy(cfg.groqModel,  DEFAULT_GROQ_MODEL, sizeof(cfg.groqModel));
  strlcpy(cfg.groqApiKey, DEFAULT_GROQ_KEY,   sizeof(cfg.groqApiKey));
}

String MemoryFs::serializeConfigJson(const RobotConfig& cfg, bool maskPasswords) {
  String j = "{";
  j += "\"robotName\":\"" + jsonEscape(cfg.robotName) + "\",";
  j += "\"apSsid\":\""    + jsonEscape(cfg.apSsid)    + "\",";
  j += "\"apPass\":\""    + (maskPasswords ? String("********") : jsonEscape(cfg.apPass)) + "\",";
  j += "\"staSsid\":\""   + jsonEscape(cfg.staSsid)   + "\",";
  j += "\"staPass\":\""   + (maskPasswords ? (cfg.staPass[0] ? String("********") : String("")) : jsonEscape(cfg.staPass)) + "\",";
  j += "\"invertMotors\":"   + String(cfg.invertMotors ? "true" : "false") + ",";
  j += "\"motorMinPwmA\":"   + String(cfg.motorMinPwmA) + ",";
  j += "\"motorMinPwmB\":"   + String(cfg.motorMinPwmB) + ",";
  j += "\"motorTrimA\":"     + String(cfg.motorTrimA) + ",";
  j += "\"motorTrimB\":"     + String(cfg.motorTrimB) + ",";
  j += "\"maxSpeedPct\":"    + String(cfg.maxSpeedPct) + ",";
  j += "\"buzzerEnabled\":"  + String(cfg.buzzerEnabled ? "true" : "false") + ",";
  j += "\"buzzerVolume\":"   + String(cfg.buzzerVolume) + ",";
  j += "\"hudEnabled\":"     + String(cfg.hudEnabled ? "true" : "false") + ",";
  j += "\"screensaverMin\":" + String(cfg.screensaverMin) + ",";
  j += "\"touchSensPct\":"   + String(cfg.touchSensPct) + ",";
  j += "\"autoExplore\":"    + String(cfg.autoExplore ? "true" : "false") + ",";
  j += "\"groqEnabled\":"    + String(cfg.groqEnabled ? "true" : "false") + ",";
  j += "\"groqAutoThought\":"+ String(cfg.groqAutoThought ? "true" : "false") + ",";
  j += "\"groqModel\":\""    + jsonEscape(cfg.groqModel) + "\",";
  j += "\"groqApiKey\":\""   + (maskPasswords ? (cfg.groqApiKey[0] ? String("********") : String("")) : jsonEscape(cfg.groqApiKey)) + "\"";
  j += "}";
  return j;
}

bool MemoryFs::applyConfigJson(const String& s, RobotConfig& cfg) {
  char buf[72];
  int iv = 0;
  bool bv = false;
  if (jsonGetString(s, "robotName", buf, sizeof(cfg.robotName)) && buf[0]) strlcpy(cfg.robotName, buf, sizeof(cfg.robotName));
  if (jsonGetString(s, "apSsid",    buf, sizeof(cfg.apSsid))    && buf[0]) strlcpy(cfg.apSsid, buf, sizeof(cfg.apSsid));
  if (jsonGetString(s, "apPass",    buf, sizeof(cfg.apPass))    && strcmp(buf, "********") != 0 && strlen(buf) >= 8) strlcpy(cfg.apPass, buf, sizeof(cfg.apPass));
  if (jsonGetString(s, "staSsid",   buf, sizeof(cfg.staSsid)))  strlcpy(cfg.staSsid, buf, sizeof(cfg.staSsid));
  if (jsonGetString(s, "staPass",   buf, sizeof(cfg.staPass))   && strcmp(buf, "********") != 0) strlcpy(cfg.staPass, buf, sizeof(cfg.staPass));
  if (jsonGetBool(s,   "invertMotors",   bv)) cfg.invertMotors = bv;
  if (jsonGetInt(s,    "motorMinPwmA",   iv)) cfg.motorMinPwmA   = (uint8_t)clampI(iv, 0, 140);
  if (jsonGetInt(s,    "motorMinPwmB",   iv)) cfg.motorMinPwmB   = (uint8_t)clampI(iv, 0, 140);
  if (jsonGetInt(s,    "motorTrimA",     iv)) cfg.motorTrimA     = (int8_t)clampI(iv, -30, 30);
  if (jsonGetInt(s,    "motorTrimB",     iv)) cfg.motorTrimB     = (int8_t)clampI(iv, -30, 30);
  if (jsonGetInt(s,    "maxSpeedPct",    iv)) cfg.maxSpeedPct    = (uint8_t)clampI(iv, 25, 100);
  if (jsonGetBool(s,   "buzzerEnabled",  bv)) cfg.buzzerEnabled  = bv;
  if (jsonGetInt(s,    "buzzerVolume",   iv)) cfg.buzzerVolume   = (uint8_t)clampI(iv, 10, 100);
  if (jsonGetBool(s,   "hudEnabled",     bv)) cfg.hudEnabled     = bv;
  if (jsonGetInt(s,    "screensaverMin", iv)) cfg.screensaverMin = (uint8_t)clampI(iv, 1, 30);
  if (jsonGetInt(s,    "touchSensPct",   iv)) cfg.touchSensPct   = (uint8_t)clampI(iv, 48, 92);
  if (jsonGetBool(s,   "autoExplore",    bv)) cfg.autoExplore    = bv;
  if (jsonGetBool(s,   "groqEnabled",    bv)) cfg.groqEnabled    = bv;
  if (jsonGetBool(s,   "groqAutoThought",bv)) cfg.groqAutoThought= bv;
  if (jsonGetString(s, "groqModel", buf, sizeof(cfg.groqModel)) && buf[0]) strlcpy(cfg.groqModel, buf, sizeof(cfg.groqModel));
  if (jsonGetString(s, "groqApiKey",buf, sizeof(cfg.groqApiKey)) && buf[0] && strcmp(buf, "********") != 0) strlcpy(cfg.groqApiKey, buf, sizeof(cfg.groqApiKey));
  return true;
}

bool MemoryFs::loadConfig(RobotConfig& cfg) {
  loadDefaultConfig(cfg);
  if (!_mounted) return false;
  FsLock lock;
  if (!LittleFS.exists(PATH_CONFIG_JSON)) {
    // Migrate buzzer preference from legacy NVS if present
    Preferences p;
    if (p.begin("noby", true)) {
      cfg.buzzerEnabled = p.getBool("buzzerOn", true);
      p.end();
    }
    return false;
  }
  File f = LittleFS.open(PATH_CONFIG_JSON, "r");
  if (!f) return false;
  String json = f.readString();
  f.close();
  applyConfigJson(json, cfg);
  Serial.println("[FS] Loaded config.json");
  return true;
}

bool MemoryFs::saveConfig(const RobotConfig& cfg) {
  if (!_mounted) return false;
  FsLock lock;
  String json = serializeConfigJson(cfg, false);
  File f = LittleFS.open(PATH_CONFIG_JSON, "w");
  if (!f) return false;
  size_t wr = f.print(json);
  f.close();
  return wr == json.length();
}

void MemoryFs::initDefaultBrain(BrainBlob& blob) {
  memset(&blob, 0, sizeof(blob));
  blob.magic   = BRAIN_MAGIC;
  blob.version = 2;

  // Context indices: [0=bias, 1=valence, 2=arousal, 3=energy, 4=boredom, 5=warmth, 6=stress, 7=recency]
  // Gentle prior biases so Noby starts friendly, curious, and non-repetitive.
  blob.weights[ACT_EXPLORE][0] =  0.20f;
  blob.weights[ACT_EXPLORE][4] =  0.35f; // boredom -> explore
  blob.weights[ACT_EXPLORE][3] =  0.25f;

  blob.weights[ACT_NUDGE][0]   =  0.30f;
  blob.weights[ACT_NUDGE][5]   =  0.35f; // warmth -> gentle approach

  blob.weights[ACT_SPIN][0]    =  0.10f;
  blob.weights[ACT_SPIN][2]    =  0.30f; // arousal -> spin

  blob.weights[ACT_DANCE][0]   =  0.15f;
  blob.weights[ACT_DANCE][1]   =  0.40f; // positive valence -> dance
  blob.weights[ACT_DANCE][3]   =  0.30f;

  blob.weights[ACT_PEEK][0]    =  0.20f;
  blob.weights[ACT_PEEK][7]    =  0.25f;

  blob.weights[ACT_PURR][0]    =  0.15f;
  blob.weights[ACT_PURR][5]    =  0.45f; // warmth -> purr

  blob.weights[ACT_CHIRP][0]   =  0.22f;
  blob.weights[ACT_CHIRP][4]   =  0.25f;

  blob.weights[ACT_RETREAT][0] = -0.25f;
  blob.weights[ACT_RETREAT][6] =  0.75f; // stress -> retreat

  blob.stats.avgHappiness = 0.55f;
  blob.stats.avgAffection = 0.35f;
}

bool MemoryFs::loadBrain(BrainBlob& blob) {
  initDefaultBrain(blob);
  if (!_mounted) return false;
  FsLock lock;
  if (!LittleFS.exists(PATH_BRAIN_BIN)) return false;
  File f = LittleFS.open(PATH_BRAIN_BIN, "r");
  if (!f || f.size() != sizeof(BrainBlob)) {
    if (f) f.close();
    return false;
  }
  BrainBlob tmp;
  size_t rd = f.read((uint8_t*)&tmp, sizeof(tmp));
  f.close();
  if (rd != sizeof(tmp) || tmp.magic != BRAIN_MAGIC || tmp.version != 2) return false;

  uint16_t storedCrc = tmp.crc16;
  tmp.crc16 = 0;
  uint16_t calc = calcCrc16((const uint8_t*)&tmp, sizeof(tmp));
  if (calc != storedCrc) {
    Serial.println("[FS] Brain CRC mismatch — using defaults");
    return false;
  }
  blob = tmp;
  Serial.printf("[FS] Loaded brain (steps=%lu, interactions=%lu, hi=%u)\n",
                (unsigned long)blob.stats.totalTrainSteps,
                (unsigned long)blob.stats.lifetimeInteractions,
                blob.stats.gameHighScore);
  return true;
}

bool MemoryFs::saveBrain(const BrainBlob& blob) {
  if (!_mounted) return false;
  FsLock lock;
  BrainBlob tmp = blob;
  tmp.magic = BRAIN_MAGIC;
  tmp.version = 2;
  tmp.crc16 = 0;
  tmp.crc16 = calcCrc16((const uint8_t*)&tmp, sizeof(tmp));
  File f = LittleFS.open(PATH_BRAIN_BIN, "w");
  if (!f) return false;
  size_t wr = f.write((const uint8_t*)&tmp, sizeof(tmp));
  f.close();
  return wr == sizeof(tmp);
}

void MemoryFs::resetBrain(BrainBlob& blob) {
  initDefaultBrain(blob);
  if (_mounted) {
    FsLock lock;
    LittleFS.remove(PATH_BRAIN_BIN);
  }
  saveBrain(blob);
}

bool MemoryFs::serializeMacroJson(const MacroDef& def, String& out) {
  out = "{";
  out += "\"name\":\"" + jsonEscape(def.name) + "\",";
  out += "\"loop\":" + String(def.loop ? "true" : "false") + ",";
  out += "\"steps\":[";
  uint8_t n = def.stepCount > MAX_MACRO_STEPS ? MAX_MACRO_STEPS : def.stepCount;
  for (uint8_t i = 0; i < n; i++) {
    const MacroStep& st = def.steps[i];
    out += "{\"l\":" + String(st.left);
    out += ",\"r\":" + String(st.right);
    out += ",\"ms\":" + String(st.durMs);
    out += ",\"f\":" + String(st.face);
    out += ",\"s\":" + String(st.sound);
    out += ",\"led\":" + String(st.led);
    out += ",\"t\":\"" + jsonEscape(st.text) + "\"}";
    if (i + 1 < n) out += ",";
  }
  out += "]}";
  return true;
}

bool MemoryFs::parseMacroJson(const String& json, MacroDef& out) {
  memset(&out, 0, sizeof(out));
  char rawName[24] = {0};
  if (!jsonGetString(json, "name", rawName, sizeof(rawName))) return false;
  sanitizeName(rawName, out.name, sizeof(out.name));
  bool lp = false;
  if (jsonGetBool(json, "loop", lp)) out.loop = lp;

  int arrStart = 0;
  if (!jsonFindKey(json, "steps", arrStart)) return false;
  arrStart = json.indexOf('[', arrStart);
  if (arrStart < 0) return false;

  int pos = arrStart + 1;
  int totalLen = (int)json.length();
  while (out.stepCount < MAX_MACRO_STEPS && pos < totalLen) {
    // Advance to next '{' or ']' outside string literals
    int objStart = -1;
    bool inStr = false;
    for (int i = pos; i < totalLen; i++) {
      char c = json[i];
      if (c == '\\' && inStr) { i++; continue; }
      if (c == '"') inStr = !inStr;
      else if (!inStr && c == ']') { pos = totalLen; break; }
      else if (!inStr && c == '{') { objStart = i; break; }
    }
    if (objStart < 0) break;

    int objEnd = -1;
    int depth = 0;
    inStr = false;
    for (int i = objStart; i < totalLen; i++) {
      char c = json[i];
      if (c == '\\' && inStr) { i++; continue; }
      if (c == '"') inStr = !inStr;
      else if (!inStr && c == '{') depth++;
      else if (!inStr && c == '}') {
        depth--;
        if (depth == 0) { objEnd = i; break; }
      }
    }
    if (objEnd < 0) break;

    String item = json.substring(objStart, objEnd + 1);
    MacroStep& st = out.steps[out.stepCount];
    memset(&st, 0, sizeof(st));
    int iv = 0;
    if (jsonGetInt(item, "l", iv))   st.left  = (int8_t)clampI(iv, -100, 100);
    if (jsonGetInt(item, "r", iv))   st.right = (int8_t)clampI(iv, -100, 100);
    if (jsonGetInt(item, "ms", iv))  st.durMs = (uint16_t)clampI(iv, 50, 10000);
    else st.durMs = 500;
    if (jsonGetInt(item, "f", iv))   st.face  = (uint8_t)clampI(iv, 0, FACE_COUNT - 1);
    if (jsonGetInt(item, "s", iv))   st.sound = (uint8_t)clampI(iv, 0, SND_COUNT - 1);
    if (jsonGetInt(item, "led", iv)) st.led   = (uint8_t)clampI(iv, 0, LED_PAT_CALM);
    jsonGetString(item, "t", st.text, sizeof(st.text));
    out.stepCount++;
    pos = objEnd + 1;
  }
  return out.stepCount > 0;
}

bool MemoryFs::saveMacro(const MacroDef& def) {
  if (!_mounted) return false;
  FsLock lock;
  String json;
  serializeMacroJson(def, json);
  File f = LittleFS.open(macroPath(def.name), "w");
  if (!f) return false;
  size_t wr = f.print(json);
  f.close();
  return wr == json.length();
}

bool MemoryFs::loadMacro(const char* name, MacroDef& out) {
  if (!_mounted || !name || !name[0]) return false;
  FsLock lock;
  String path = macroPath(name);
  if (!LittleFS.exists(path)) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  String json = f.readString();
  f.close();
  return parseMacroJson(json, out);
}

bool MemoryFs::deleteMacro(const char* name) {
  if (!_mounted || !name || !name[0]) return false;
  FsLock lock;
  return LittleFS.remove(macroPath(name));
}

int MemoryFs::listMacros(String names[], int maxNames) {
  if (!_mounted) return 0;
  FsLock lock;
  File dir = LittleFS.open(DIR_MACROS);
  if (!dir || !dir.isDirectory()) return 0;
  int count = 0;
  File entry = dir.openNextFile();
  while (entry && count < maxNames) {
    String fn = entry.name();
    int slash = fn.lastIndexOf('/');
    if (slash >= 0) fn = fn.substring(slash + 1);
    if (fn.endsWith(".json")) {
      fn = fn.substring(0, fn.length() - 5);
      names[count++] = fn;
    }
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
  return count;
}

void MemoryFs::seedDefaultMacros() {
  if (!_mounted) return;
  String existing[4];
  if (listMacros(existing, 4) > 0) return;

  MacroDef m;
  // 1. Hello Dance
  memset(&m, 0, sizeof(m));
  strlcpy(m.name, "hello_dance", sizeof(m.name));
  m.stepCount = 5;
  m.steps[0] = {  45, -45, 320, FACE_HAPPY,   SND_HAPPY,   LED_PAT_SPARKLE, "Hi there!" };
  m.steps[1] = { -45,  45, 320, FACE_EXCITED, SND_NONE,    LED_PAT_SPARKLE, "So glad!" };
  m.steps[2] = {  55,  55, 280, FACE_CUTE,    SND_PLAYFUL, LED_PAT_HEARTBEAT, "" };
  m.steps[3] = { -40, -40, 260, FACE_WINK,    SND_CONFIRM, LED_PAT_SPARKLE, "Ready!" };
  m.steps[4] = {   0,   0, 400, FACE_HAPPY,   SND_NONE,    LED_PAT_BREATH,  "" };
  saveMacro(m);

  // 2. Patrol Box
  memset(&m, 0, sizeof(m));
  strlcpy(m.name, "patrol_box", sizeof(m.name));
  m.stepCount = 6;
  m.steps[0] = {  50,  50, 750, FACE_AWAKE,      SND_CURIOUS, LED_PAT_CALM, "Patrol leg 1" };
  m.steps[1] = {  60, -60, 420, FACE_SUSPICIOUS, SND_CLICK,   LED_PAT_CALM, "Scanning..." };
  m.steps[2] = {  50,  50, 750, FACE_AWAKE,      SND_NONE,    LED_PAT_CALM, "Patrol leg 2" };
  m.steps[3] = {  60, -60, 420, FACE_SUSPICIOUS, SND_CLICK,   LED_PAT_CALM, "All clear!" };
  m.steps[4] = { -50, -50, 500, FACE_COOL,       SND_CONFIRM, LED_PAT_CALM, "Returning" };
  m.steps[5] = {   0,   0, 300, FACE_NEUTRAL,    SND_NONE,    LED_PAT_BREATH, "" };
  saveMacro(m);

  // 3. Purr Cuddle
  memset(&m, 0, sizeof(m));
  strlcpy(m.name, "purr_cuddle", sizeof(m.name));
  m.stepCount = 5;
  m.steps[0] = {  25, -25, 160, FACE_LOVE, SND_LOVE, LED_PAT_HEARTBEAT, "Purrrr..." };
  m.steps[1] = { -25,  25, 160, FACE_LOVE, SND_NONE, LED_PAT_HEARTBEAT, "" };
  m.steps[2] = {  25, -25, 160, FACE_CUTE, SND_NONE, LED_PAT_HEARTBEAT, "Warm & cozy" };
  m.steps[3] = { -25,  25, 160, FACE_CUTE, SND_NONE, LED_PAT_HEARTBEAT, "" };
  m.steps[4] = {   0,   0, 400, FACE_LOVE, SND_HAPPY, LED_PAT_BREATH,   "" };
  saveMacro(m);

  // 4. Victory Spin
  memset(&m, 0, sizeof(m));
  strlcpy(m.name, "victory_spin", sizeof(m.name));
  m.stepCount = 4;
  m.steps[0] = {  80, -80, 650, FACE_EXCITED, SND_GAME_WIN, LED_PAT_SPARKLE, "Woohoo!!" };
  m.steps[1] = { -80,  80, 650, FACE_COOL,    SND_NONE,     LED_PAT_SPARKLE, "Spinning!" };
  m.steps[2] = {  45,  45, 250, FACE_WINK,    SND_HAPPY,    LED_PAT_HEARTBEAT, "" };
  m.steps[3] = {   0,   0, 300, FACE_HAPPY,   SND_NONE,     LED_PAT_BREATH, "" };
  saveMacro(m);

  Serial.println("[FS] Seeded 4 built-in choreography macros");
}

void MemoryFs::appendJournal(const char* kind, const char* detail) {
  if (!_mounted) return;
  FsLock lock;
  if (LittleFS.exists(PATH_JOURNAL_LOG)) {
    File chk = LittleFS.open(PATH_JOURNAL_LOG, "r");
    size_t sz = chk ? chk.size() : 0;
    if (chk) chk.close();
    if (sz > MAX_JOURNAL_BYTES) {
      LittleFS.remove("/journal.prev.jsonl");
      LittleFS.rename(PATH_JOURNAL_LOG, "/journal.prev.jsonl");
    }
  }
  File f = LittleFS.open(PATH_JOURNAL_LOG, "a");
  if (!f) return;
  f.printf("{\"ms\":%lu,\"k\":\"%s\",\"d\":\"%s\"}\n",
           (unsigned long)millis(),
           jsonEscape(kind).c_str(),
           jsonEscape(detail).c_str());
  f.close();
}

String MemoryFs::readJournalTail(size_t maxBytes) {
  if (!_mounted) return String("");
  FsLock lock;
  if (!LittleFS.exists(PATH_JOURNAL_LOG)) return String("");
  File f = LittleFS.open(PATH_JOURNAL_LOG, "r");
  if (!f) return String("");
  size_t sz = f.size();
  if (sz > maxBytes) {
    f.seek(sz - maxBytes);
    f.readStringUntil('\n'); // align to next line start
  }
  String out = f.readString();
  f.close();
  return out;
}

void MemoryFs::clearJournal() {
  if (!_mounted) return;
  FsLock lock;
  LittleFS.remove(PATH_JOURNAL_LOG);
  LittleFS.remove("/journal.prev.jsonl");
}
