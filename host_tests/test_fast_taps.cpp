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

  int tapCount = 0;
  TouchGesture g;
  // Two fast taps 100ms apart
  for (int t = 0; t < 2; t++) {
    g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 900;
    step(5); // 50ms press
    g_mock_touch[TOUCH_PINS[PL_RIGHT]] = 1400;
    step(5); // 50ms release — TG_TAP must appear immediately with NO 340ms wait!
    bool gotTapThisCycle = false;
    while (touchDsp.popGesture(g)) {
      if (g.type == TG_DOUBLE_TAP) { printf("FAIL: unexpected DOUBLE_TAP\n"); return 1; }
      if (g.type == TG_TAP && g.plate == PL_RIGHT) { tapCount++; gotTapThisCycle = true; }
    }
    if (!gotTapThisCycle) { printf("FAIL: tap %d was delayed or lost\n", t + 1); return 2; }
  }
  if (tapCount != 2) { printf("FAIL: expected 2 taps, got %d\n", tapCount); return 3; }
  printf("PASS: test_fast_taps\n");
  return 0;
}
