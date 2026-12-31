#include <stdio.h>
#include "Arduino.h"
#include "touch_dsp.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};

static void setAll(uint16_t v) {
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) g_mock_touch[TOUCH_PINS[i]] = v;
}
static void step(int n) {
  for (int i = 0; i < n; i++) { g_mock_millis += 10; touchDsp.tick10ms(g_mock_millis); }
}

int main() {
  RobotConfig cfg{};
  cfg.touchSensPct = 84;
  setAll(1400);
  touchDsp.begin(&cfg, false);

  // 1) Hold Left+Right for 5.2s -> must emit ONLY TG_FORCE_AP (NO TG_CONNECT_WIFI!)
  g_mock_touch[TOUCH_PINS[PL_LEFT]] = 900;
  g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 900;
  step(525);
  bool sawWifi = false, sawAp = false, sawBack = false, sawTap = false;
  TouchGesture g;
  while (touchDsp.popGesture(g)) {
    if (g.type == TG_CONNECT_WIFI) sawWifi = true;
    if (g.type == TG_FORCE_AP) sawAp = true;
    if (g.type == TG_HOLD_BACK) sawBack = true;
    if (g.type == TG_TAP) sawTap = true;
  }
  if (!sawAp || sawWifi) {
    printf("FAIL: 5s chord emitted ap=%d wifi=%d\n", sawAp, sawWifi); return 1;
  }

  // Lift RIGHT first, keep LEFT held for 1s -> must NOT emit BACK or TAP!
  g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 1400;
  step(100);
  g_mock_touch[TOUCH_PINS[PL_LEFT]] = 1400;
  step(10);
  while (touchDsp.popGesture(g)) {
    if (g.type == TG_HOLD_BACK) sawBack = true;
    if (g.type == TG_TAP) sawTap = true;
  }
  if (sawBack || sawTap) {
    printf("FAIL: lifting one pad after chord fired back=%d tap=%d\n", sawBack, sawTap); return 2;
  }

  // 2) Hold Left+Right for 3.0s and release -> must emit TG_CONNECT_WIFI ONLY on release!
  g_mock_touch[TOUCH_PINS[PL_LEFT]] = 900;
  g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 900;
  step(305);
  while (touchDsp.popGesture(g)) {
    if (g.type == TG_CONNECT_WIFI) { printf("FAIL: wifi fired before release\n"); return 3; }
    if (g.type == TG_FORCE_AP) { printf("FAIL: AP fired at 3s\n"); return 4; }
  }
  g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 1400;
  step(10);
  sawWifi = false; sawBack = false;
  while (touchDsp.popGesture(g)) {
    if (g.type == TG_CONNECT_WIFI) sawWifi = true;
    if (g.type == TG_HOLD_BACK) sawBack = true;
  }
  if (!sawWifi || sawBack) {
    printf("FAIL: 3s release wifi=%d back=%d\n", sawWifi, sawBack); return 5;
  }
  g_mock_touch[TOUCH_PINS[PL_LEFT]] = 1400;
  step(10);
  printf("PASS: test_chords\n");
  return 0;
}
