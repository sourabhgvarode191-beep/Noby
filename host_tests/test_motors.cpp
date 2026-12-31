#include <stdio.h>
#include "Arduino.h"
#include "motion_engine.h"

uint32_t g_mock_millis = 1000;
uint16_t g_mock_touch[40] = {};

int main() {
  RobotConfig cfg{};
  cfg.motorMinPwmA = 55;
  cfg.motorMinPwmB = 55;
  cfg.maxSpeedPct = 100;
  motion.begin(&cfg);

  // 1) Start from boot -> kick PWM (55 + 55 = 110) must fire
  g_mock_millis = 1000;
  motion.setManualDrive(0, 100);
  motion.tick10ms(1000);
  uint8_t kickPwm = motion.getLeftPwm();
  if (kickPwm != 110) {
    printf("FAIL: expected initial kick 110, got %u\n", kickPwm); return 1;
  }

  // Advance past kick window (22ms)
  motion.tick10ms(1040);
  uint8_t runPwm = motion.getLeftPwm();
  if (runPwm == 110) {
    printf("FAIL: kick did not expire\n"); return 2;
  }

  // 2) stopAll() -> restart MUST apply kick again
  motion.stopAll();
  g_mock_millis = 1100;
  motion.setManualDrive(0, 100);
  motion.tick10ms(1100);
  if (motion.getLeftPwm() != 110) {
    printf("FAIL: kick did not fire after stopAll() (got %u)\n", motion.getLeftPwm()); return 3;
  }

  // 3) Reversal -> after MOTOR_REV_DEAD_MS (40ms) coast, kick MUST fire again
  g_mock_millis = 1200;
  motion.setManualDrive(0, -100);
  motion.tick10ms(1200);
  if (motion.getLeftPwm() != 0) {
    printf("FAIL: expected coast 0 on reversal (got %u)\n", motion.getLeftPwm()); return 4;
  }
  motion.tick10ms(1250);
  if (motion.getLeftPwm() != 110) {
    printf("FAIL: kick did not fire after reversal coast (got %u)\n", motion.getLeftPwm()); return 5;
  }

  printf("PASS: test_motors\n");
  return 0;
}
