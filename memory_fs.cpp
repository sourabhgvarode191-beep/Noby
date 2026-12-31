#include "memory_fs.h"
#include <LittleFS.h>
#include <string.h>
#include <stdlib.h>
#ifdef ESP32
#include <esp_system.h>
#endif

MemoryFs memoryFs;

void MemoryFs::lock() {
#ifdef ESP32
  if (_fsMutex) xSemaphoreTakeRecursive(_fsMutex, portMAX_DELAY);
#endif
}

void MemoryFs::unlock() {
#ifdef ESP32
  if (_fsMutex) xSemaphoreGiveRecursive(_fsMutex);
#endif
}

namespace {
struct FsLock {
  explicit FsLock(MemoryFs& fs) : _fs(fs) { _fs.lock(); }
  ~FsLock() { _fs.unlock(); }
  FsLock(const FsLock&) = delete;
  FsLock& operator=(const FsLock&) = delete;
  MemoryFs& _fs;
};
}  // namespace

static const char* findKeyVal(const char* json, const char* key) {
  char pat[40];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(json, pat);
  if (!p) return nullptr;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  if (*p != ':') return nullptr;
  p++;
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}

static const char* findJsonObjEnd(const char* objStart) {
  if (!objStart || *objStart != '{') return nullptr;
  int depth = 0;
  bool inString = false;
  bool escaped = false;
  for (const char* p = objStart; *p; p++) {
    char c = *p;
    if (inString) {
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') inString = false;
      continue;
    }
    if (c == '"') inString = true;
    else if (c == '{') depth++;
    else if (c == '}') {
      if (--depth == 0) return p;
      if (depth < 0) return nullptr;
    }
  }
  return nullptr;
}

static bool getJsonStr(const char* json, const char* key, char* out, size_t len) {
  const char* p = findKeyVal(json, key);
  if (!p || *p != '"') return false;
  p++;
  size_t w = 0;
  while (*p && *p != '"' && w + 1 < len) {
    if (*p == '\\' && *(p + 1)) {
      p++;
      if (*p == 'n') out[w++] = '\n';
      else if (*p == 'r') out[w++] = '\r';
      else if (*p == 't') out[w++] = '\t';
      else out[w++] = *p;
      p++;
    } else {
      out[w++] = *p++;
    }
  }
  out[w] = '\0';
  return true;
}

static bool getJsonInt(const char* json, const char* key, int32_t& out) {
  const char* p = findKeyVal(json, key);
  if (!p) return false;
  if ((*p >= '0' && *p <= '9') || *p == '-') {
    out = (int32_t)strtol(p, nullptr, 10);
    return true;
  }
  return false;
}

static bool getJsonDouble(const char* json, const char* key, double& out) {
  const char* p = findKeyVal(json, key);
  if (!p) return false;
  if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '.') {
    out = strtod(p, nullptr);
    return true;
  }
  return false;
}

static bool getJsonBool(const char* json, const char* key, bool& out) {
  const char* p = findKeyVal(json, key);
  if (!p) return false;
  if (strncmp(p, "true", 4) == 0)  { out = true;  return true; }
  if (strncmp(p, "false", 5) == 0) { out = false; return true; }
  if (*p == '1') { out = true;  return true; }
  if (*p == '0') { out = false; return true; }
  return false;
}

static bool skipWs(const char*& p) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return *p != '\0';
}

static bool parseJsonValue(const char*& p, int depth);

static bool parseJsonString(const char*& p) {
  if (*p != '"') return false;
  p++;
  while (*p) {
    unsigned char c = (unsigned char)*p;
    if (c == '"') { p++; return true; }
    if (c < 0x20) return false;
    if (c == '\\') {
      p++;
      if (!*p) return false;
      char e = *p++;
      if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') continue;
      if (e == 'u') {
        for (int i = 0; i < 4; i++) {
          char h = *p++;
          bool hex = (h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F');
          if (!hex) return false;
        }
        continue;
      }
      return false;
    }
    p++;
  }
  return false;
}

static bool parseJsonNumber(const char*& p) {
  if (*p == '-') p++;
  if (*p == '0') p++;
  else if (*p >= '1' && *p <= '9') { while (*p >= '0' && *p <= '9') p++; }
  else return false;
  if (*p == '.') {
    p++;
    if (!(*p >= '0' && *p <= '9')) return false;
    while (*p >= '0' && *p <= '9') p++;
  }
  if (*p == 'e' || *p == 'E') {
    p++;
    if (*p == '+' || *p == '-') p++;
    if (!(*p >= '0' && *p <= '9')) return false;
    while (*p >= '0' && *p <= '9') p++;
  }
  return true;
}

static bool parseJsonValue(const char*& p, int depth) {
  if (depth > 16 || !skipWs(p)) return false;
  if (*p == '"') return parseJsonString(p);
  if (*p == '{') {
    p++;
    if (!skipWs(p)) return false;
    if (*p == '}') { p++; return true; }
    for (;;) {
      if (!skipWs(p) || !parseJsonString(p)) return false;
      if (!skipWs(p) || *p != ':') return false;
      p++;
      if (!parseJsonValue(p, depth + 1)) return false;
      if (!skipWs(p)) return false;
      if (*p == ',') { p++; continue; }
      if (*p == '}') { p++; return true; }
      return false;
    }
  }
  if (*p == '[') {
    p++;
    if (!skipWs(p)) return false;
    if (*p == ']') { p++; return true; }
    for (;;) {
      if (!parseJsonValue(p, depth + 1)) return false;
      if (!skipWs(p)) return false;
      if (*p == ',') { p++; continue; }
      if (*p == ']') { p++; return true; }
      return false;
    }
  }
  if (strncmp(p, "true", 4) == 0)  { p += 4; return true; }
  if (strncmp(p, "false", 5) == 0) { p += 5; return true; }
  if (strncmp(p, "null", 4) == 0)  { p += 4; return true; }
  if (*p == '-' || (*p >= '0' && *p <= '9')) return parseJsonNumber(p);
  return false;
}

bool MemoryFs::isValidJson(const char* s) {
  if (!s) return false;
  const char* p = s;
  if (!parseJsonValue(p, 0)) return false;
  skipWs(p);
  return *p == '\0';
}

bool MemoryFs::isValidPin(const char* s) {
  if (!s || strlen(s) != 6) return false;
  for (int i = 0; i < 6; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

bool MemoryFs::constTimeEq(const char* a, const char* b) {
  if (!a || !b) return false;
  size_t la = strlen(a), lb = strlen(b);
  if (la == 0 || la != lb) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < la; i++) diff |= (uint8_t)(a[i] ^ b[i]);
  return diff == 0;
}

static uint32_t nobyRandU32() {
#ifdef ESP32
  return esp_random();
#else
  return (uint32_t)rand();
#endif
}

void MemoryFs::generateRandomPin(char out[7]) {
  for (int i = 0; i < 6; i++) out[i] = (char)('0' + (nobyRandU32() % 10));
  out[6] = '\0';
}

void MemoryFs::generateRandomApPass(char out[11]) {
  static const char ALPH[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  const size_t n = sizeof(ALPH) - 1;
  for (int i = 0; i < 10; i++) out[i] = ALPH[nobyRandU32() % n];
  out[10] = '\0';
}

String MemoryFs::jsonEscape(const char* s) {
  String out;
  out.reserve(strlen(s) + 8);
  while (*s) {
    char c = *s++;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if ((uint8_t)c >= 0x20) out += c;
  }
  return out;
}

bool MemoryFs::begin() {
#ifdef ESP32
  if (!_fsMutex) _fsMutex = xSemaphoreCreateRecursiveMutex();
#endif
  FsLock guard(*this);
  _mounted = LittleFS.begin(true);
  if (!_mounted) Serial.println("[FS] ERROR: LittleFS mount failed");
  return _mounted;
}

bool MemoryFs::atomicWriteFile(const char* path, const String& content) {
  FsLock guard(*this);
  if (!_mounted) return false;
  String tmp = String(path) + ".tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;
  size_t written = f.print(content);
  f.flush();
  f.close();
  if (written != content.length()) {
    LittleFS.remove(tmp);
    return false;
  }
  return LittleFS.rename(tmp, path);  // Atomic overwrite on LittleFS
}

void MemoryFs::loadDefaultConfig(RobotConfig& cfg) {
  memset(&cfg, 0, sizeof(cfg));
  strlcpy(cfg.robotName, DEFAULT_ROBOT_NAME, sizeof(cfg.robotName));
  strlcpy(cfg.apSsid, DEFAULT_AP_SSID, sizeof(cfg.apSsid));
  generateRandomApPass(cfg.apPass);
  generateRandomPin(cfg.authPin);
  strlcpy(cfg.pingTarget, DEFAULT_PING_TARGET, sizeof(cfg.pingTarget));
  cfg.pingIntervalSec = DEFAULT_PING_INT_SEC;
  strlcpy(cfg.speedUrl, DEFAULT_SPEED_URL, sizeof(cfg.speedUrl));
  cfg.tzOffsetSec     = DEFAULT_TZ_OFFSET_S;
  strlcpy(cfg.ntpServer, DEFAULT_NTP_SERVER, sizeof(cfg.ntpServer));
  cfg.sleepTimeoutSec = DEFAULT_SLEEP_SEC;  // 0 = NEVER
  cfg.oledContrast    = DEFAULT_OLED_CONTRAST;
  cfg.buzzerEnabled      = false;              // OFF by default
  cfg.buzzerVolume       = 70;
  cfg.touchSensPct       = TOUCH_DEFAULT_SENS;
  cfg.pinkLedOnTouch     = true;               // Pink LED pulses on every touch!
  cfg.bleEnabled         = true;               // Always-on BLE NUS (huge_app partition)
  cfg.invertMotors       = false;
  cfg.autoRoamEnabled    = true;
  cfg.roamMoveEnabled    = false;              // Movement OFF by default (desk drop safety)
  cfg.roamBuzzerEnabled  = false;              // Silent autonomous wake by default
  cfg.happyWiggleEnabled = true;
  cfg.bootToEyes         = false;
  cfg.roamIntervalMin    = DEFAULT_ROAM_MIN;
  cfg.roamMaxMovesDay    = DEFAULT_ROAM_MAX_DAY;
  cfg.motorMinPwmA       = 55;
  cfg.motorMinPwmB    = 55;
  cfg.motorTrimA      = 0;
  cfg.motorTrimB      = 0;
  cfg.maxSpeedPct     = 90;
  cfg.firstBootDone   = false;
}

bool MemoryFs::loadConfig(RobotConfig& cfg) {
  FsLock guard(*this);
  loadDefaultConfig(cfg);
  if (!_mounted || !LittleFS.exists(PATH_CONFIG_JSON)) {
    if (_mounted) saveConfig(cfg);
    return false;
  }
  File f = LittleFS.open(PATH_CONFIG_JSON, "r");
  if (!f) return false;
  String json = f.readString();
  f.close();
  bool ok = applyConfigJson(json, cfg);
  // Migrate pre-3.4 configs cleanly, and migrate pre-35 once to disable roam movement by default
  bool isV34 = (json.indexOf("\"cfgVer\":34") >= 0);
  bool isV35 = (json.indexOf("\"cfgVer\":35") >= 0);
  bool needSave = false;
  if (!isV34 && !isV35) {
    cfg.sleepTimeoutSec    = 0;
    cfg.pinkLedOnTouch     = true;
    cfg.bleEnabled         = true;
    cfg.autoRoamEnabled    = true;
    cfg.roamMoveEnabled    = false;
    cfg.roamBuzzerEnabled  = false;
    cfg.happyWiggleEnabled = true;
    needSave = true;
  } else if (!isV35) {
    cfg.roamMoveEnabled    = false;
    needSave = true;
  }
  if (!isValidPin(cfg.authPin)) {
    generateRandomPin(cfg.authPin);
    needSave = true;
  }
  if (cfg.apPass[0] == '\0' || strcmp(cfg.apPass, DEFAULT_AP_PASS) == 0) {
    generateRandomApPass(cfg.apPass);
    needSave = true;
  }
  if (needSave) saveConfig(cfg);
  return ok;
}

bool MemoryFs::saveConfig(const RobotConfig& cfg) {
  FsLock guard(*this);
  return atomicWriteFile(PATH_CONFIG_JSON, serializeConfigForFlash(cfg));
}

static String buildConfigJson(const RobotConfig& cfg, bool maskApPass) {
  String s;
  s.reserve(640);
  s += "{";
  s += "\"cfgVer\":35,";
  s += "\"robotName\":\"" + MemoryFs::jsonEscape(cfg.robotName) + "\",";
  s += "\"apSsid\":\"" + MemoryFs::jsonEscape(cfg.apSsid) + "\",";
  s += "\"apPass\":\"";
  s += maskApPass ? "****" : MemoryFs::jsonEscape(cfg.apPass).c_str();
  s += "\",";
  s += "\"authPin\":\"";
  s += maskApPass ? "****" : MemoryFs::jsonEscape(cfg.authPin).c_str();
  s += "\",";
  s += "\"pingTarget\":\"" + MemoryFs::jsonEscape(cfg.pingTarget) + "\",";
  s += "\"pingIntervalSec\":" + String(cfg.pingIntervalSec) + ",";
  s += "\"speedUrl\":\"" + MemoryFs::jsonEscape(cfg.speedUrl) + "\",";
  s += "\"tzOffsetSec\":" + String(cfg.tzOffsetSec) + ",";
  s += "\"ntpServer\":\"" + MemoryFs::jsonEscape(cfg.ntpServer) + "\",";
  s += "\"sleepTimeoutSec\":" + String(cfg.sleepTimeoutSec) + ",";
  s += "\"oledContrast\":" + String(cfg.oledContrast) + ",";
  s += "\"buzzerEnabled\":" + String(cfg.buzzerEnabled ? "true" : "false") + ",";
  s += "\"buzzerVolume\":" + String(cfg.buzzerVolume) + ",";
  s += "\"touchSensPct\":" + String(cfg.touchSensPct) + ",";
  s += "\"pinkLedOnTouch\":" + String(cfg.pinkLedOnTouch ? "true" : "false") + ",";
  s += "\"bleEnabled\":" + String(cfg.bleEnabled ? "true" : "false") + ",";
  s += "\"invertMotors\":" + String(cfg.invertMotors ? "true" : "false") + ",";
  s += "\"autoRoamEnabled\":" + String(cfg.autoRoamEnabled ? "true" : "false") + ",";
  s += "\"roamMoveEnabled\":" + String(cfg.roamMoveEnabled ? "true" : "false") + ",";
  s += "\"roamBuzzerEnabled\":" + String(cfg.roamBuzzerEnabled ? "true" : "false") + ",";
  s += "\"happyWiggleEnabled\":" + String(cfg.happyWiggleEnabled ? "true" : "false") + ",";
  s += "\"bootToEyes\":" + String(cfg.bootToEyes ? "true" : "false") + ",";
  s += "\"roamIntervalMin\":" + String(cfg.roamIntervalMin) + ",";
  s += "\"roamMaxMovesDay\":" + String(cfg.roamMaxMovesDay) + ",";
  s += "\"motorMinPwmA\":" + String(cfg.motorMinPwmA) + ",";
  s += "\"motorMinPwmB\":" + String(cfg.motorMinPwmB) + ",";
  s += "\"motorTrimA\":" + String(cfg.motorTrimA) + ",";
  s += "\"motorTrimB\":" + String(cfg.motorTrimB) + ",";
  s += "\"maxSpeedPct\":" + String(cfg.maxSpeedPct) + ",";
  s += "\"firstBootDone\":" + String(cfg.firstBootDone ? "true" : "false");
  s += "}";
  return s;
}

String MemoryFs::serializeConfigJson(const RobotConfig& cfg) {
  return buildConfigJson(cfg, true);
}

String MemoryFs::serializeConfigForFlash(const RobotConfig& cfg) {
  return buildConfigJson(cfg, false);
}

bool MemoryFs::applyConfigJson(const String& json, RobotConfig& cfg) {
  const char* s = json.c_str();
  char tmp[96];
  int32_t iv;
  bool bv;

  if (getJsonStr(s, "robotName", tmp, sizeof(cfg.robotName))) strlcpy(cfg.robotName, tmp, sizeof(cfg.robotName));
  if (getJsonStr(s, "apSsid", tmp, sizeof(cfg.apSsid)) && tmp[0]) strlcpy(cfg.apSsid, tmp, sizeof(cfg.apSsid));
  if (getJsonStr(s, "apPass", tmp, sizeof(cfg.apPass)) && strcmp(tmp, "****") != 0 && strlen(tmp) >= 8) {
    strlcpy(cfg.apPass, tmp, sizeof(cfg.apPass));
  }
  if (getJsonStr(s, "authPin", tmp, sizeof(cfg.authPin)) && strcmp(tmp, "****") != 0 && MemoryFs::isValidPin(tmp)) {
    strlcpy(cfg.authPin, tmp, sizeof(cfg.authPin));
  }
  if (getJsonStr(s, "pingTarget", tmp, sizeof(cfg.pingTarget)) && tmp[0]) strlcpy(cfg.pingTarget, tmp, sizeof(cfg.pingTarget));
  if (getJsonInt(s, "pingIntervalSec", iv)) cfg.pingIntervalSec = (uint8_t)clampI(iv, 2, 60);
  if (getJsonStr(s, "speedUrl", tmp, sizeof(cfg.speedUrl))) strlcpy(cfg.speedUrl, tmp, sizeof(cfg.speedUrl));
  if (getJsonInt(s, "tzOffsetSec", iv)) cfg.tzOffsetSec = clampI(iv, -43200, 50400);
  if (getJsonStr(s, "ntpServer", tmp, sizeof(cfg.ntpServer)) && tmp[0]) strlcpy(cfg.ntpServer, tmp, sizeof(cfg.ntpServer));
  if (getJsonInt(s, "sleepTimeoutSec", iv)) cfg.sleepTimeoutSec = (uint16_t)clampI(iv, 0, 3600);
  if (getJsonInt(s, "oledContrast", iv)) cfg.oledContrast = (uint8_t)clampI(iv, 20, 255);
  if (getJsonBool(s, "buzzerEnabled", bv)) cfg.buzzerEnabled = bv;
  if (getJsonInt(s, "buzzerVolume", iv)) cfg.buzzerVolume = (uint8_t)clampI(iv, 10, 100);
  if (getJsonInt(s, "touchSensPct", iv)) cfg.touchSensPct = (uint8_t)clampI(iv, 50, 94);
  if (getJsonBool(s, "pinkLedOnTouch", bv)) cfg.pinkLedOnTouch = bv;
  if (getJsonBool(s, "bleEnabled", bv)) cfg.bleEnabled = bv;
  if (getJsonBool(s, "invertMotors", bv)) cfg.invertMotors = bv;
  if (getJsonBool(s, "autoRoamEnabled", bv)) cfg.autoRoamEnabled = bv;
  if (getJsonBool(s, "roamMoveEnabled", bv)) cfg.roamMoveEnabled = bv;
  if (getJsonBool(s, "roamBuzzerEnabled", bv)) cfg.roamBuzzerEnabled = bv;
  if (getJsonBool(s, "happyWiggleEnabled", bv)) cfg.happyWiggleEnabled = bv;
  if (getJsonBool(s, "bootToEyes", bv)) cfg.bootToEyes = bv;
  if (getJsonInt(s, "roamIntervalMin", iv)) cfg.roamIntervalMin = (uint16_t)clampI(iv, 1, 180);
  if (getJsonInt(s, "roamMaxMovesDay", iv)) cfg.roamMaxMovesDay = (uint16_t)clampI(iv, 0, 200);
  if (getJsonInt(s, "motorMinPwmA", iv)) cfg.motorMinPwmA = (uint8_t)clampI(iv, 0, 140);
  if (getJsonInt(s, "motorMinPwmB", iv)) cfg.motorMinPwmB = (uint8_t)clampI(iv, 0, 140);
  if (getJsonInt(s, "motorTrimA", iv)) cfg.motorTrimA = (int8_t)clampI(iv, -30, 30);
  if (getJsonInt(s, "motorTrimB", iv)) cfg.motorTrimB = (int8_t)clampI(iv, -30, 30);
  if (getJsonInt(s, "maxSpeedPct", iv)) cfg.maxSpeedPct = (uint8_t)clampI(iv, 30, 100);
  if (getJsonBool(s, "firstBootDone", bv)) cfg.firstBootDone = bv;
  return true;
}

// ---- Dynamic Multi-Wi-Fi List (/wifi.json) ----
int MemoryFs::loadWifiList(WifiProfile list[], int maxCount) {
  FsLock guard(*this);
  int count = 0;
  if (_mounted && LittleFS.exists(PATH_WIFI_JSON)) {
    File f = LittleFS.open(PATH_WIFI_JSON, "r");
    if (f) {
      String json = f.readString();
      f.close();
      WifiProfile empty[1] = {};
      count = applyWifiJson(json, empty, 0, list, maxCount);
    }
  }
  // Auto-seed local_secrets.h network if no saved profiles exist yet
  if (count == 0 && DEFAULT_WIFI_SSID[0] != '\0' && maxCount > 0) {
    strlcpy(list[0].ssid, DEFAULT_WIFI_SSID, sizeof(list[0].ssid));
    strlcpy(list[0].pass, DEFAULT_WIFI_PASS, sizeof(list[0].pass));
    count = 1;
    saveWifiList(list, count);
  }
  return count;
}

bool MemoryFs::saveWifiList(const WifiProfile list[], int count) {
  FsLock guard(*this);
  return atomicWriteFile(PATH_WIFI_JSON, serializeWifiJson(list, count, false));
}

bool MemoryFs::hasSavedWifi(const WifiProfile list[], int count) const {
  for (int i = 0; i < count; i++) {
    if (list[i].ssid[0] != '\0') return true;
  }
  return false;
}

String MemoryFs::serializeWifiJson(const WifiProfile list[], int count, bool maskPass) {
  String s = "[";
  int out = 0;
  for (int i = 0; i < count; i++) {
    if (!list[i].ssid[0]) continue;
    if (out > 0) s += ",";
    s += "{\"ssid\":\"" + jsonEscape(list[i].ssid) + "\",\"pass\":\"";
    if (maskPass) s += (list[i].pass[0] ? "****" : "");
    else s += jsonEscape(list[i].pass);
    s += "\"}";
    out++;
  }
  s += "]";
  return s;
}

int MemoryFs::applyWifiJson(const String& json, const WifiProfile oldList[], int oldCount, WifiProfile outList[], int maxCount) {
  const char* s = json.c_str();
  const char* cur = strchr(s, '[');
  if (!cur) return oldCount;
  cur++;
  int count = 0;
  while (count < maxCount) {
    const char* objStart = strchr(cur, '{');
    if (!objStart) break;
    const char* objEnd = findJsonObjEnd(objStart);
    if (!objEnd) break;
    String slice = json.substring(objStart - s, (objEnd - s) + 1);
    char ssid[33] = {0}, pass[65] = {0};
    if (getJsonStr(slice.c_str(), "ssid", ssid, sizeof(ssid)) && ssid[0]) {
      getJsonStr(slice.c_str(), "pass", pass, sizeof(pass));
      // Preserve existing password if client sent masked "****"
      if (strcmp(pass, "****") == 0) {
        pass[0] = '\0';
        for (int k = 0; k < oldCount; k++) {
          if (strcmp(oldList[k].ssid, ssid) == 0) {
            strlcpy(pass, oldList[k].pass, sizeof(pass));
            break;
          }
        }
      }
      strlcpy(outList[count].ssid, ssid, sizeof(outList[count].ssid));
      strlcpy(outList[count].pass, pass, sizeof(outList[count].pass));
      count++;
    }
    cur = objEnd + 1;
  }
  return count;
}

void MemoryFs::loadDefaultAlarms(AlarmItem alarms[MAX_ALARMS]) {
  for (int i = 0; i < MAX_ALARMS; i++) {
    alarms[i].enabled  = false;
    alarms[i].hour24   = 7;
    alarms[i].minute   = 0;
    alarms[i].daysMask = 0x7F;
    snprintf(alarms[i].label, sizeof(alarms[i].label), "Alarm %d", i + 1);
  }
}

bool MemoryFs::loadAlarms(AlarmItem alarms[MAX_ALARMS]) {
  FsLock guard(*this);
  loadDefaultAlarms(alarms);
  if (!_mounted || !LittleFS.exists(PATH_ALARMS_JSON)) return false;
  File f = LittleFS.open(PATH_ALARMS_JSON, "r");
  if (!f) return false;
  String json = f.readString();
  f.close();
  return applyAlarmsJson(json, alarms);
}

bool MemoryFs::saveAlarms(const AlarmItem alarms[MAX_ALARMS]) {
  FsLock guard(*this);
  return atomicWriteFile(PATH_ALARMS_JSON, serializeAlarmsJson(alarms));
}

String MemoryFs::serializeAlarmsJson(const AlarmItem alarms[MAX_ALARMS]) {
  String s = "[";
  for (int i = 0; i < MAX_ALARMS; i++) {
    if (i > 0) s += ",";
    s += "{\"enabled\":" + String(alarms[i].enabled ? "true" : "false");
    s += ",\"hour24\":" + String(alarms[i].hour24);
    s += ",\"minute\":" + String(alarms[i].minute);
    s += ",\"daysMask\":" + String(alarms[i].daysMask);
    s += ",\"label\":\"" + jsonEscape(alarms[i].label) + "\"}";
  }
  s += "]";
  return s;
}

bool MemoryFs::applyAlarmsJson(const String& json, AlarmItem alarms[MAX_ALARMS]) {
  const char* s = json.c_str();
  const char* cur = strchr(s, '[');
  if (!cur) return false;
  cur++;
  for (int i = 0; i < MAX_ALARMS; i++) {
    const char* objStart = strchr(cur, '{');
    if (!objStart) break;
    const char* objEnd = findJsonObjEnd(objStart);
    if (!objEnd) break;
    String slice = json.substring(objStart - s, (objEnd - s) + 1);
    bool bv; int32_t iv; char lbl[16];
    if (getJsonBool(slice.c_str(), "enabled", bv)) alarms[i].enabled = bv;
    if (getJsonInt(slice.c_str(), "hour24", iv)) alarms[i].hour24 = (uint8_t)clampI(iv, 0, 23);
    if (getJsonInt(slice.c_str(), "minute", iv)) alarms[i].minute = (uint8_t)clampI(iv, 0, 59);
    if (getJsonInt(slice.c_str(), "daysMask", iv)) alarms[i].daysMask = (uint8_t)(iv & 0x7F);
    if (getJsonStr(slice.c_str(), "label", lbl, sizeof(lbl)) && lbl[0]) {
      strlcpy(alarms[i].label, lbl, sizeof(alarms[i].label));
    }
    cur = objEnd + 1;
  }
  return true;
}

bool MemoryFs::loadClockPersist(ClockPersist& cp) {
  FsLock guard(*this);
  cp.rtcScale       = 1.0;
  cp.lastNtpEpoch   = 0;
  cp.lastSavedEpoch = 0;
  cp.syncCount      = 0;
  cp.lastErrMs      = 0;
  if (!_mounted || !LittleFS.exists(PATH_CLOCK_JSON)) return false;
  File f = LittleFS.open(PATH_CLOCK_JSON, "r");
  if (!f) return false;
  String json = f.readString();
  f.close();
  double dv; int32_t iv;
  if (getJsonDouble(json.c_str(), "rtcScale", dv) && dv > 0.90 && dv < 1.10) cp.rtcScale = dv;
  if (getJsonDouble(json.c_str(), "lastNtpEpoch", dv) && dv > 1700000000.0) cp.lastNtpEpoch = (int64_t)dv;
  if (getJsonDouble(json.c_str(), "lastSavedEpoch", dv) && dv > 1700000000.0) cp.lastSavedEpoch = (int64_t)dv;
  if (getJsonInt(json.c_str(), "syncCount", iv) && iv >= 0) cp.syncCount = (uint32_t)iv;
  if (getJsonInt(json.c_str(), "lastErrMs", iv)) cp.lastErrMs = iv;
  return true;
}

bool MemoryFs::saveClockPersist(const ClockPersist& cp) {
  FsLock guard(*this);
  char buf[200];
  snprintf(buf, sizeof(buf),
           "{\"rtcScale\":%.8f,\"lastNtpEpoch\":%lld,\"lastSavedEpoch\":%lld,\"syncCount\":%lu,\"lastErrMs\":%ld}",
           cp.rtcScale, (long long)cp.lastNtpEpoch, (long long)cp.lastSavedEpoch,
           (unsigned long)cp.syncCount, (long)cp.lastErrMs);
  return atomicWriteFile(PATH_CLOCK_JSON, String(buf));
}
