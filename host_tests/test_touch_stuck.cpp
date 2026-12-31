#include <stdio.h>
#include "Arduino.h"
#include "touch_dsp.h"

uint32_t g_mock_millis = 0;
uint16_t g_mock_touch[40] = {};

static void setAll(uint16_t v) {
  for (uint8_t i = 0; i < TOUCH_COUNT; i++) g_mock_touch[TOUCH_PINS[i]] = v;
}

int main() {
  RobotConfig cfg{};
  cfg.touchSensPct = 84;

  // 1) Boot untouched around 1400
  setAll(1400);
  touchDsp.begin(&cfg, false);
  if (touchDsp.getBase(PL_HEAD) != 1400) {
    printf("FAIL: initial base=%u\n", touchDsp.getBase(PL_HEAD)); return 1;
  }

  // 2) Manual calibration rejected while pad is touched
  g_mock_touch[TOUCH_PINS[PL_HEAD]] = 900;
  for (int k = 0; k < 5; k++) { g_mock_millis += 10; touchDsp.tick10ms(g_mock_millis); }
  if (!touchDsp.isActive(PL_HEAD)) {
    printf("FAIL: expected PL_HEAD active\n"); return 2;
  }
  if (touchDsp.startCalibration()) {
    printf("FAIL: startCalibration should reject while touched\n"); return 3;
  }

  // 3) Stuck pad (>15s) recalibrates and clears active with no release/tap events
  TouchGesture g;
  while (touchDsp.popGesture(g)) {} // drain TG_PRESS
  g_mock_millis += 15100;
  touchDsp.tick10ms(g_mock_millis);
  if (touchDsp.isActive(PL_HEAD)) {
    printf("FAIL: pad stayed active after 15.1s\n"); return 4;
  }
  if (touchDsp.getBase(PL_HEAD) != 900) {
    printf("FAIL: stuck pad baseline not recalibrated (got %u)\n", touchDsp.getBase(PL_HEAD)); return 5;
  }
  while (touchDsp.popGesture(g)) {
    printf("FAIL: unexpected gesture %d during stuck recal\n", (int)g.type); return 6;
  }

  // 4) Finger lifts back to 1400 -> baseline recovers upward cleanly without spurious events
  g_mock_touch[TOUCH_PINS[PL_HEAD]] = 1400;
  for (int k = 0; k < 120; k++) { g_mock_millis += 10; touchDsp.tick10ms(g_mock_millis); }
  if (touchDsp.getBase(PL_HEAD) < 1300) {
    printf("FAIL: baseline did not recover upward (got %u)\n", touchDsp.getBase(PL_HEAD)); return 7;
  }

  // 5) Touch-wake boot while finger holds pad low preserves saved RTC baseline
  touchDsp.configureDeepSleepWakeup();
  g_mock_touch[TOUCH_PINS[PL_HEAD]] = 900; // still holding during wake
  touchDsp.begin(&cfg, true);
  if (touchDsp.getBase(PL_HEAD) < 1300) {
    printf("FAIL: wake calibration poisoned baseline (got %u)\n", touchDsp.getBase(PL_HEAD)); return 8;
  }

  printf("PASS: test_touch_stuck\n");
  return 0;
}
