#include <stdio.h>
#include "Arduino.h"
#include "LittleFS.h"
#include "memory_fs.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};
MockLittleFS LittleFS;

int main() {
  if (!MemoryFs::isValidJson("{\"a\":1,\"b\":[true,false,null,-3.5,\"x\\\"y\"]}")) {
    printf("FAIL: valid JSON rejected\n"); return 1;
  }
  if (!MemoryFs::isValidJson("[{\"ssid\":\"a}b\",\"pass\":\"p}q\"}]")) {
    printf("FAIL: valid JSON with '}' inside string rejected\n"); return 2;
  }
  if (MemoryFs::isValidJson("{\"a\":1")) {
    printf("FAIL: truncated object accepted\n"); return 3;
  }
  if (MemoryFs::isValidJson("[{\"ssid\":\"abc\",\"pass\":\"123\"}")) {
    printf("FAIL: truncated array accepted\n"); return 4;
  }
  if (MemoryFs::isValidJson("{\"a\":1} garbage")) {
    printf("FAIL: trailing garbage accepted\n"); return 5;
  }
  if (MemoryFs::isValidJson("{\"a\":\"unterminated}")) {
    printf("FAIL: unterminated string accepted\n"); return 6;
  }
  if (MemoryFs::isValidJson("{\"a\":1,}")) {
    printf("FAIL: trailing comma accepted\n"); return 7;
  }
  printf("PASS: test_json_valid\n");
  return 0;
}
