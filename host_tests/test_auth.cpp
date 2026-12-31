#include <stdio.h>
#include <string.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "memory_fs.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  memoryFs.begin();
  RobotConfig cfg;
  memoryFs.loadDefaultConfig(cfg);
  if (!MemoryFs::isValidPin(cfg.authPin)) {
    printf("FAIL: default authPin invalid: '%s'\n", cfg.authPin); return 1;
  }
  if (strlen(cfg.apPass) != 10 || strcmp(cfg.apPass, DEFAULT_AP_PASS) == 0) {
    printf("FAIL: default apPass not randomized: '%s'\n", cfg.apPass); return 2;
  }
  String pub = memoryFs.serializeConfigJson(cfg);
  if (pub.find(cfg.authPin) != std::string::npos || pub.find("\"authPin\":\"****\"") == std::string::npos) {
    printf("FAIL: serializeConfigJson leaked authPin: %s\n", pub.c_str()); return 3;
  }
  if (!MemoryFs::constTimeEq("123456", "123456") || MemoryFs::constTimeEq("123456", "123457") ||
      MemoryFs::constTimeEq("123456", "12345") || MemoryFs::constTimeEq("", "")) {
    printf("FAIL: constTimeEq failed\n"); return 4;
  }

  // Saved config with legacy default AP pass & missing authPin must auto-upgrade
  LittleFS.files[PATH_CONFIG_JSON] = "{\"cfgVer\":35,\"apPass\":\"12345678\"}";
  RobotConfig upg;
  memoryFs.loadConfig(upg);
  if (!MemoryFs::isValidPin(upg.authPin) || strcmp(upg.apPass, "12345678") == 0) {
    printf("FAIL: legacy AP pass / missing PIN not upgraded\n"); return 5;
  }

  // Reload must preserve both
  RobotConfig re;
  memoryFs.loadConfig(re);
  if (strcmp(re.authPin, upg.authPin) != 0 || strcmp(re.apPass, upg.apPass) != 0) {
    printf("FAIL: generated PIN/apPass did not persist\n"); return 6;
  }
  printf("PASS: test_auth\n");
  return 0;
}
