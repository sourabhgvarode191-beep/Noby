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
  strlcpy(cfg.apPass, "MySecret99!", sizeof(cfg.apPass));
  if (!memoryFs.saveConfig(cfg)) {
    printf("FAIL: saveConfig failed\n");
    return 1;
  }

  // Client serializer MUST mask apPass
  String pub = memoryFs.serializeConfigJson(cfg);
  if (pub.find("MySecret99!") != std::string::npos || pub.find("\"apPass\":\"****\"") == std::string::npos) {
    printf("FAIL: public serializer leaked apPass: %s\n", pub.c_str());
    return 2;
  }

  // Reboot: reload config from LittleFS
  RobotConfig reloaded;
  memoryFs.loadConfig(reloaded);
  if (strcmp(reloaded.apPass, "MySecret99!") != 0) {
    printf("FAIL: custom apPass lost on reboot! got '%s'\n", reloaded.apPass);
    return 3;
  }
  printf("PASS: test_config_appass\n");
  return 0;
}
