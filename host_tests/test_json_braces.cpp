#include <stdio.h>
#include <string.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "memory_fs.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  WifiProfile wifi[4] = {};
  int n = memoryFs.applyWifiJson(
      "[{\"ssid\":\"My{WiFi}\",\"pass\":\"p}w\\\"d{1}\"}]", nullptr, 0, wifi, 4);
  if (n != 1 || strcmp(wifi[0].ssid, "My{WiFi}") != 0 ||
      strcmp(wifi[0].pass, "p}w\"d{1}") != 0) {
    printf("FAIL: wifi braces ssid='%s' pass='%s' n=%d\n", wifi[0].ssid, wifi[0].pass, n);
    return 1;
  }

  AlarmItem alarms[MAX_ALARMS];
  memoryFs.loadDefaultAlarms(alarms);
  if (!memoryFs.applyAlarmsJson(
          "[{\"enabled\":true,\"hour24\":7,\"minute\":30,\"daysMask\":127,\"label\":\"A}1\"}]",
          alarms) ||
      strcmp(alarms[0].label, "A}1") != 0 || alarms[0].hour24 != 7 ||
      alarms[0].minute != 30) {
    printf("FAIL: alarm braces label='%s' hour=%u minute=%u\n",
           alarms[0].label, alarms[0].hour24, alarms[0].minute);
    return 2;
  }

  printf("PASS: test_json_braces\n");
  return 0;
}
