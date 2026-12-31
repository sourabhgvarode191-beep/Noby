#include <stdio.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "memory_fs.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  memoryFs.begin();
  // Default config has roamMoveEnabled == false
  RobotConfig def;
  memoryFs.loadDefaultConfig(def);
  if (def.roamMoveEnabled) {
    printf("FAIL: default roamMoveEnabled should be false\n"); return 1;
  }

  // Simulate saved v34 config with roamMoveEnabled:true and sleepTimeoutSec:120
  LittleFS.files[PATH_CONFIG_JSON] =
    "{\"cfgVer\":34,\"robotName\":\"Noby\",\"sleepTimeoutSec\":120,\"roamMoveEnabled\":true,\"roamIntervalMin\":15}";
  RobotConfig migrated;
  memoryFs.loadConfig(migrated);
  if (migrated.roamMoveEnabled) {
    printf("FAIL: v34 config did not migrate roamMoveEnabled to false\n"); return 2;
  }
  if (migrated.sleepTimeoutSec != 120 || migrated.roamIntervalMin != 15) {
    printf("FAIL: migration clobbered user settings (slp=%u int=%u)\n",
           migrated.sleepTimeoutSec, migrated.roamIntervalMin); return 3;
  }

  // Once migrated to v35, explicitly enabling roamMoveEnabled must persist across reboot
  migrated.roamMoveEnabled = true;
  memoryFs.saveConfig(migrated);
  RobotConfig afterEnable;
  memoryFs.loadConfig(afterEnable);
  if (!afterEnable.roamMoveEnabled) {
    printf("FAIL: v35 user opt-in roamMoveEnabled was overwritten!\n"); return 4;
  }
  printf("PASS: test_roam_migration\n");
  return 0;
}
