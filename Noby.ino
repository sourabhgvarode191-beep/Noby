/*
 * ============================================================================
 *  NobyOS 3.4.0 — Apple-Style Cockpit, Multi-Wi-Fi, Live Graphs & Cute Tank Bot
 *
 *  Verified Touch Plates (touch_pins.txt; L<->R actions flipped):
 *    Cheek : GPIO 33 (T8) -> Cheek  |  Head  : GPIO 4  (T0) -> Head
 *    Right : GPIO 32 (T9) -> Left   |  Left  : GPIO 15 (T3) -> Right
 * ============================================================================
 */

#include "config.h"
#include "robot_types.h"
#include "memory_fs.h"
#include "touch_dsp.h"
#include "motion_engine.h"
#include "audio_led.h"
#include "rtc_clock.h"
#include "oled_ui.h"
#include "net_diag.h"
#include "net_cockpit.h"
#include "ble_ctrl.h"
#include "serial_cli.h"

#include <esp_sleep.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

static RobotConfig   gConfig;
static AlarmItem     gAlarms[MAX_ALARMS];
static WifiProfile   gWifiList[MAX_WIFI_PROFILES];
static int           gWifiCount = 0;
static QueueHandle_t gCmdQueue = nullptr;
static QueueHandle_t gNetCmdQueue = nullptr;

static RobotSnapshot gSharedSnap;
static NetSummary    gSharedNet;
static portMUX_TYPE  gCrossMux = portMUX_INITIALIZER_UNLOCKED;

static WakeReasonId  gWakeReason = WAKE_POWERON;
static unsigned long gLastActivityMs = 0;
static unsigned long gLastCtrlMs = 0;
static unsigned long gLastOledMs = 0;
static bool          gSleepPending = false;
static bool          gNetStartInAp = false;
static bool          gWakeSplashArmed = false;
static bool          gNetTaskStarted = false;
static bool          gAlarmTouchActive = false;
static bool          gAlarmTouchHandled = false;
static uint32_t      gAlarmTouchStartMs = 0;
static bool          gSwPressConsumed[TOUCH_COUNT] = {};
static MenuActionId  gPendingConfirmAct = MA_NONE;
static uint32_t      gPendingConfirmUntilMs = 0;

// Autonomous idle tank roam (bounded strictly inside ~15-30 cm) + silent cute phrases
static unsigned long gNextRoamMs = 0;
static unsigned long gLastDriveMs = 0;
static uint8_t       gRoamStep   = 0;
static uint16_t      gRoamMovesToday = 0;
static uint8_t       gRoamLastDay    = 0;
static const char* const CUTE_LINES[] = {
  "Hi!", "Meow~", "Anyone here?", "Purr...", "Boop?", "*blink*", "Nya!", "Hehe!"
};
static const uint8_t CD_PRESETS_MIN[] = { 5, 10, 20, 30, 60 };
static uint8_t gCdPresetIdx = 0;

enum NetOp : uint8_t {
  NET_OP_NONE = 0,
  NET_OP_FORCE_AP,
  NET_OP_CONNECT_WIFI,
  NET_OP_SYNC_NTP
};

static void triggerHappyWiggle() {
  if (!gConfig.happyWiggleEnabled) return;
  if (motion.isManualDriving() || motion.isMicroActive()) return;
  motion.setMicroTank((gRoamStep % 2 == 0) ? 22 : -22, (gRoamStep % 2 == 0) ? -22 : 22, 160);
  gRoamStep++;
}

static void scheduleNextRoam(unsigned long now) {
  uint32_t baseMs = (uint32_t)clampI(gConfig.roamIntervalMin, 1, 180) * 60000UL;
  gNextRoamMs = now + baseMs + (now % 18000UL);
}

static void markActive(unsigned long now) {
  gLastActivityMs = now;
  oledUi.setDimmed(false);
  scheduleNextRoam(now);
}

static void postNetOp(NetOp op) {
  if (gNetCmdQueue) {
    uint8_t v = (uint8_t)op;
    xQueueSend(gNetCmdQueue, &v, 0);
  }
}

static void enterDeepSleepNow() {
  Serial.println("[PWR] Entering deep sleep (OLED off, touchpad + alarm wake)...");
  Serial.flush();
  delay(40);
  motion.forcePinsLowForSleep();
  audioLed.setSleepLedsOff();
  oledUi.powerOffForSleep();
  bleCtrl.shutdownForSleep();
  if (gNetTaskStarted) netCockpit.shutdownWifiForSleep();
  rtcClock.prepareForSleep();
  rtcClock.savePersist();

  touchDsp.configureDeepSleepWakeup();
  uint64_t nextAlarmUs = rtcClock.getNextAlarmWakeUs();
  if (nextAlarmUs > 0) {
    esp_sleep_enable_timer_wakeup(nextAlarmUs);
  }
  esp_deep_sleep_start();
}

static void applyMenuAction(MenuActionId act, unsigned long now) {
  bool needsConfirm = (act == MA_SLEEP_NOW || act == MA_FORCE_AP || act == MA_RESET_SW || act == MA_RESET_CD);
  if (needsConfirm) {
    bool confirmed = (gPendingConfirmAct == act && !timeReached((uint32_t)now, gPendingConfirmUntilMs));
    if (!confirmed) {
      gPendingConfirmAct = act;
      gPendingConfirmUntilMs = (uint32_t)now + 4000UL;
      if (act == MA_SLEEP_NOW && rtcClock.swIsRunning()) oledUi.showToast("SW lost! Tap again", 2000);
      else if (act == MA_SLEEP_NOW) oledUi.showToast("Tap again: Sleep", 1800);
      else if (act == MA_FORCE_AP)  oledUi.showToast("Tap again: AP", 1800);
      else if (act == MA_RESET_SW)  oledUi.showToast("Tap again: Rst SW", 1800);
      else                          oledUi.showToast("Tap again: Rst CD", 1800);
      markActive(now);
      return;
    }
    gPendingConfirmAct = MA_NONE;
  } else {
    gPendingConfirmAct = MA_NONE;
  }

  switch (act) {
    case MA_GO_CLOCK:     oledUi.setPage(PAGE_CLOCK); break;
    case MA_GO_FACE:      oledUi.setPage(PAGE_FACE); break;
    case MA_GO_STOPWATCH: oledUi.setPage(PAGE_STOPWATCH); break;
    case MA_GO_COUNTDOWN: oledUi.setPage(PAGE_COUNTDOWN); break;
    case MA_RESET_SW:
      rtcClock.swReset();
      oledUi.setPage(PAGE_STOPWATCH);
      oledUi.showToast("SW Reset!", 1200);
      break;
    case MA_RESET_CD:
      rtcClock.cdReset();
      oledUi.setPage(PAGE_COUNTDOWN);
      oledUi.showToast("Timer Reset!", 1200);
      break;
    case MA_GO_NET:       oledUi.setPage(PAGE_NET); netDiag.requestPingNow(); break;
    case MA_GO_ALARMS:    oledUi.setPage(PAGE_ALARMS); break;
    case MA_RUN_SPEEDTEST:
      oledUi.setPage(PAGE_NET);
      netDiag.requestSpeedTest();
      oledUi.showToast("Speed test...", 1400);
      break;
    case MA_TOGGLE_ROAM:
      gConfig.autoRoamEnabled = !gConfig.autoRoamEnabled;
      memoryFs.saveConfig(gConfig);
      oledUi.showToast(gConfig.autoRoamEnabled ? "Roam: ON" : "Roam: OFF", 1300);
      break;
    case MA_BLUETOOTH_INFO:
      gConfig.bleEnabled = !gConfig.bleEnabled;
      bleCtrl.setEnabled(gConfig.bleEnabled);
      memoryFs.saveConfig(gConfig);
      oledUi.showToast(gConfig.bleEnabled ? "BLE: ON" : "BLE: OFF", 1500);
      break;
    case MA_SLEEP_NOW:
      gSleepPending = true;
      break;
    case MA_FORCE_AP:
      postNetOp(NET_OP_FORCE_AP);
      oledUi.setPage(PAGE_SETUP_AP);
      oledUi.showToast("Setup AP Mode", 1500);
      break;
    default: break;
  }
  markActive(now);
}

static void handleGesture(const TouchGesture& g, unsigned long now) {
  if (g.type == TG_PRESS) {
    if (g.plate < TOUCH_COUNT) {
      Serial.printf("[TOUCH] press %s (GPIO %u) raw=%u base=%u\n",
                    plateToName(g.plate), (unsigned)TOUCH_PINS[g.plate],
                    (unsigned)touchDsp.getRaw(g.plate), (unsigned)touchDsp.getBase(g.plate));
    }
    markActive(now);
    if (gConfig.pinkLedOnTouch) audioLed.pulsePink(240); // Pink LED on EVERY touch!
    if (motion.isMicroActive()) motion.stopAll();
    if (rtcClock.isAlarmRinging() && !gAlarmTouchActive) {
      gAlarmTouchActive = true;
      gAlarmTouchHandled = false;
      gAlarmTouchStartMs = (uint32_t)now;
      return;
    }
    if (!gAlarmTouchActive && !oledUi.isMenuActive() && oledUi.getPage() == PAGE_STOPWATCH) {
      if (g.plate == PL_CHEEK) {
        rtcClock.swToggle((uint32_t)now);
        audioLed.pulsePink(160);
        gSwPressConsumed[PL_CHEEK] = true;
      } else if (g.plate == PL_HEAD) {
        rtcClock.swLap((uint32_t)now);
        if (rtcClock.swIsRunning()) audioLed.pulsePink(140);
        gSwPressConsumed[PL_HEAD] = true;
      }
    }
    return;
  }
  if (g.type == TG_RELEASE) {
    if (gAlarmTouchActive) {
      if (!gAlarmTouchHandled && rtcClock.isAlarmRinging()) {
        gAlarmTouchHandled = true;
        touchDsp.clearPendingTaps();
        if (g.holdMs >= TOUCH_BACK_HOLD_MS) {
          rtcClock.stopAlarm();
          audioLed.stopAlarmBuzzer();
          oledUi.setPage(PAGE_CLOCK);
          oledUi.showToast("Alarm Stopped", 1500);
        } else {
          rtcClock.snoozeAlarm(300);
          audioLed.stopAlarmBuzzer();
          oledUi.setPage(PAGE_CLOCK);
          oledUi.showToast("Snoozed 5 min", 1500);
        }
      }
      if (!touchDsp.anyActive()) {
        gAlarmTouchActive = false;
        gAlarmTouchHandled = false;
      }
    }
    return;
  }
  if (gAlarmTouchActive) return; // Consume whole touch when dismissing/snoozing alarm

  markActive(now);
  OledPage page = oledUi.getPage();

  if (g.type == TG_CONNECT_WIFI) {
    audioLed.setPattern(LED_PAT_WIFI, 2200);
    postNetOp(NET_OP_CONNECT_WIFI);
    oledUi.setPage(PAGE_NET);
    oledUi.showToast("Connecting WiFi", 1800);
    return;
  }
  if (g.type == TG_FORCE_AP) {
    audioLed.setPattern(LED_PAT_WIFI, 2000);
    postNetOp(NET_OP_FORCE_AP);
    oledUi.setPage(PAGE_SETUP_AP);
    oledUi.showToast("Setup AP Mode", 2000);
    return;
  }
  if (g.type == TG_RESET_TIMER) {
    if (page == PAGE_COUNTDOWN) {
      rtcClock.cdReset();
      oledUi.showToast("Timer Reset", 1200);
    } else {
      rtcClock.swReset();
      oledUi.showToast("Stopwatch Reset", 1200);
    }
    audioLed.pulsePink(220);
    return;
  }

  if (g.type == TG_HOLD_BACK) {
    if (oledUi.isMenuActive()) oledUi.exitMenu();
    else if (page == PAGE_FACE) oledUi.enterMenu();
    else oledUi.setPage(PAGE_FACE);
    audioLed.playSound(SND_CLICK);
    return;
  }

  if (oledUi.isMenuActive()) {
    if (g.type == TG_TAP && g.plate == PL_LEFT)  { oledUi.moveMenu(-1); audioLed.playSound(SND_CLICK); }
    if (g.type == TG_TAP && g.plate == PL_RIGHT) { oledUi.moveMenu(1);  audioLed.playSound(SND_CLICK); }
    if (g.type == TG_TAP && (g.plate == PL_CHEEK || g.plate == PL_HEAD)) {
      applyMenuAction(oledUi.selectMenu(), now);
      audioLed.playSound(SND_CONFIRM);
    }
    return;
  }

  if (page == PAGE_FACE) {
    if (g.type == TG_TAP && g.plate == PL_CHEEK) {
      oledUi.setFace((gRoamStep % 2 == 0) ? FACE_HAPPY : FACE_GIGGLE, 2200);
      oledUi.showToast((gRoamStep % 2 == 0) ? "Meow~" : "Hehe!", 1100);
      triggerHappyWiggle();
      audioLed.playSound(SND_HAPPY);
    } else if (g.type == TG_TAP && g.plate == PL_HEAD) {
      oledUi.setPage(PAGE_CLOCK);
    } else if (g.type == TG_TAP && g.plate == PL_LEFT) {
      oledUi.setGaze(-7.0f, 0.0f, 1200);
    } else if (g.type == TG_TAP && g.plate == PL_RIGHT) {
      oledUi.setGaze(7.0f, 0.0f, 1200);
    }
  } else if (page == PAGE_STOPWATCH) {
    if (g.type == TG_TAP && g.plate == PL_CHEEK) {
      if (gSwPressConsumed[PL_CHEEK]) gSwPressConsumed[PL_CHEEK] = false;
      else { rtcClock.swToggle((uint32_t)now); audioLed.pulsePink(160); }
    } else if (g.type == TG_TAP && g.plate == PL_HEAD) {
      if (gSwPressConsumed[PL_HEAD]) gSwPressConsumed[PL_HEAD] = false;
      else { rtcClock.swLap((uint32_t)now); if (rtcClock.swIsRunning()) audioLed.pulsePink(140); }
    } else if (g.type == TG_TAP && g.plate == PL_LEFT) {
      oledUi.setPage(PAGE_CLOCK);
    } else if (g.type == TG_TAP && g.plate == PL_RIGHT) {
      oledUi.setPage(PAGE_COUNTDOWN);
    }
  } else if (page == PAGE_COUNTDOWN) {
    if (g.type == TG_TAP && g.plate == PL_CHEEK) {
      rtcClock.cdToggle();
      audioLed.pulsePink(160);
    } else if (g.type == TG_TAP && g.plate == PL_HEAD) {
      if (rtcClock.cdIsRunning()) {
        oledUi.showToast("Pause timer first", 1200);
      } else {
        // Offline preset cycling: 5m -> 10m -> 20m -> 30m -> 1h
        gCdPresetIdx = (gCdPresetIdx + 1) % 5;
        uint8_t mins = CD_PRESETS_MIN[gCdPresetIdx];
        rtcClock.cdSet(mins / 60, mins % 60, 0);
        char tbuf[16];
        snprintf(tbuf, sizeof(tbuf), mins >= 60 ? "Set: 1 Hour" : "Set: %u min", mins);
        oledUi.showToast(tbuf, 1100);
      }
    } else if (g.type == TG_TAP && g.plate == PL_LEFT) {
      oledUi.setPage(PAGE_STOPWATCH);
    } else if (g.type == TG_TAP && g.plate == PL_RIGHT) {
      oledUi.setPage(PAGE_NET);
      netDiag.requestPingNow();
    }
  } else {
    const OledPage ring[5] = { PAGE_CLOCK, PAGE_STOPWATCH, PAGE_COUNTDOWN, PAGE_NET, PAGE_ALARMS };
    int idx = 0;
    for (int i = 0; i < 5; i++) if (ring[i] == page) idx = i;
    if (g.type == TG_TAP && g.plate == PL_RIGHT) oledUi.setPage(ring[(idx + 1) % 5]);
    else if (g.type == TG_TAP && g.plate == PL_LEFT) oledUi.setPage(ring[(idx + 4) % 5]);
    else if (g.type == TG_TAP && g.plate == PL_CHEEK && page == PAGE_CLOCK) {
      oledUi.setPage(PAGE_FACE);
      oledUi.setFace(FACE_HAPPY, 1800);
      audioLed.pulsePink(380);
    } else if (g.type == TG_TAP && g.plate == PL_HEAD) {
      oledUi.enterMenu();
    }
  }
}

static void processCommand(const CommandMsg& cmd, unsigned long now) {
  switch (cmd.type) {
    case CMD_DRIVE:
      motion.setManualDrive(cmd.i1, cmd.i2);
      gLastDriveMs = now;
      markActive(now);
      break;
    case CMD_STOP:
      motion.stopAll();
      gLastDriveMs = now;
      break;
    case CMD_SET_PAGE:
      oledUi.setPage((OledPage)clampI(cmd.i1, 0, PAGE_COUNT - 1));
      markActive(now);
      break;
    case CMD_SET_FACE: {
      FaceExpr fx = (FaceExpr)clampI(cmd.i1, 0, FACE_COUNT - 1);
      oledUi.setPage(PAGE_FACE);
      oledUi.setFace(fx, cmd.i2 > 0 ? cmd.i2 : 2400);
      if (fx == FACE_HAPPY || fx == FACE_GIGGLE || fx == FACE_LOVE) {
        triggerHappyWiggle();
      }
      markActive(now);
      break;
    }
    case CMD_HAPPY:
      oledUi.setPage(PAGE_FACE);
      oledUi.setFace(FACE_HAPPY, 2400);
      oledUi.showToast("Meow~", 1200);
      triggerHappyWiggle();
      audioLed.pulsePink(420);
      audioLed.playSound(SND_HAPPY);
      markActive(now);
      break;
    case CMD_SAY:
      oledUi.setPage(PAGE_FACE);
      oledUi.setFace(FACE_CURIOUS, 2000);
      oledUi.showToast(cmd.text, 2200);
      markActive(now);
      break;
    case CMD_SW_TOGGLE: rtcClock.swToggle((uint32_t)now); markActive(now); break;
    case CMD_SW_LAP:    rtcClock.swLap((uint32_t)now); markActive(now); break;
    case CMD_SW_RESET:  rtcClock.swReset(); markActive(now); break;
    case CMD_CD_SET:    rtcClock.cdSet((uint8_t)cmd.i1, (uint8_t)cmd.i2, (uint8_t)cmd.f1); markActive(now); break;
    case CMD_CD_TOGGLE: rtcClock.cdToggle(); markActive(now); break;
    case CMD_CD_RESET:  rtcClock.cdReset(); markActive(now); break;
    case CMD_ALARM_STOP:
      rtcClock.stopAlarm();
      audioLed.stopAlarmBuzzer();
      if (oledUi.getPage() == PAGE_ALARM_RING) oledUi.setPage(PAGE_CLOCK);
      markActive(now);
      break;
    case CMD_ALARM_TEST:
      rtcClock.triggerTestAlarm();
      oledUi.setPage(PAGE_ALARM_RING);
      audioLed.startAlarmBuzzer();
      markActive(now);
      break;
    case CMD_ALARM_SAVE: rtcClock.reloadAlarms(gAlarms); break;
    case CMD_FORCE_AP:
      postNetOp(NET_OP_FORCE_AP);
      oledUi.setPage(PAGE_SETUP_AP);
      markActive(now);
      break;
    case CMD_CONNECT_WIFI:
      postNetOp(NET_OP_CONNECT_WIFI);
      oledUi.setPage(PAGE_NET);
      markActive(now);
      break;
    case CMD_SLEEP_NOW: gSleepPending = true; break;
    case CMD_WAKE:      markActive(now); break;
    case CMD_CALIBRATE_TOUCH:
      if (touchDsp.startCalibration()) oledUi.showToast("Calibrating...", 1000);
      else oledUi.showToast("Release pads!", 1400);
      markActive(now);
      break;
    case CMD_APPLY_CONFIG:
      oledUi.applyContrast(gConfig.oledContrast);
      bleCtrl.setEnabled(gConfig.bleEnabled);
      netDiag.requestPingNow();
      markActive(now);
      break;
    case CMD_SYNC_NTP:     postNetOp(NET_OP_SYNC_NTP); break;
    case CMD_PING_NOW:     netDiag.requestPingNow(); break;
    case CMD_SPEEDTEST_WAN: netDiag.requestSpeedTest(); markActive(now); break;
    default: break;
  }
}

static void tickAutoRoam(unsigned long now, const NetSummary& ns) {
  if (!gConfig.autoRoamEnabled || rtcClock.isAlarmRinging() || rtcClock.swIsRunning()
      || rtcClock.cdIsRunning() || motion.isManualDriving() || motion.isMicroActive()
      || (gLastDriveMs != 0 && elapsedMs((uint32_t)now, (uint32_t)gLastDriveMs) < 5000UL)
      || ns.apMode || oledUi.isMenuActive() || oledUi.getPage() != PAGE_FACE) {
    return;
  }
  // Reset daily move counter at midnight
  ClockSnapshot cs;
  rtcClock.snapshot(cs);
  if (cs.day != gRoamLastDay) {
    gRoamLastDay = cs.day;
    gRoamMovesToday = 0;
  }
  if (!timeReached((uint32_t)now, (uint32_t)gNextRoamMs)) return;

  scheduleNextRoam(now);

  uint8_t idx = (uint8_t)((now / 13) % (sizeof(CUTE_LINES) / sizeof(CUTE_LINES[0])));
  FaceExpr faces[5] = { FACE_HAPPY, FACE_GIGGLE, FACE_LOVE, FACE_WINK, FACE_CURIOUS };
  oledUi.setFace(faces[idx % 5], 2600);
  oledUi.showToast(CUTE_LINES[idx], 1600);
  audioLed.pulsePink(260);
  audioLed.pulseSoftChirp(); // Strictly silent unless roamBuzzerEnabled == true

  if (gConfig.roamMoveEnabled && gRoamMovesToday < gConfig.roamMaxMovesDay) {
    gRoamMovesToday++;
    switch (gRoamStep % 4) {
      case 0: motion.setMicroTank( 22,  22, 180); break;
      case 1: motion.setMicroTank(-22, -22, 180); break;
      case 2: motion.setMicroTank( 24, -24, 170); break;
      case 3: motion.setMicroTank(-24,  24, 170); break;
    }
    gRoamStep++;
  }
}

static void netTask(void* arg) {
  (void)arg;
  netCockpit.begin(&gConfig, gAlarms, gWifiList, &gWifiCount, gCmdQueue, gNetStartInAp);
  netDiag.startPingTask();

  for (;;) {
    unsigned long now = millis();
    uint8_t op = 0;
    if (gNetCmdQueue && xQueueReceive(gNetCmdQueue, &op, 0) == pdTRUE) {
      if (op == NET_OP_FORCE_AP)          netCockpit.enterSetupApMode();
      else if (op == NET_OP_CONNECT_WIFI) netCockpit.connectBestSavedWifi();
      else if (op == NET_OP_SYNC_NTP) {
        bool ok = rtcClock.syncFromNtp(gConfig.ntpServer);
        Serial.printf("[CLK] NTP sync %s\n", ok ? "OK" : "FAILED");
      }
    }

    RobotSnapshot snap;
    portENTER_CRITICAL(&gCrossMux);
    snap = gSharedSnap;
    portEXIT_CRITICAL(&gCrossMux);

    netCockpit.tick(now, snap);

    NetSummary ns;
    netCockpit.getNetSummary(ns);
    portENTER_CRITICAL(&gCrossMux);
    gSharedNet = ns;
    portEXIT_CRITICAL(&gCrossMux);

    vTaskDelay(pdMS_TO_TICKS(4));
  }
}

static void buildSnapshot(unsigned long now, const NetSummary& net, RobotSnapshot& out) {
  out.uptimeMs = now;
  out.freeHeap = ESP.getFreeHeap();
  out.cpuMhz   = getCpuFrequencyMhz();
  out.oledFps  = oledUi.getFps();
  out.wakeReason = gWakeReason;

  uint32_t idleMs = elapsedMs((uint32_t)now, (uint32_t)gLastActivityMs);
  uint32_t slpMs  = (uint32_t)gConfig.sleepTimeoutSec * 1000UL;
  if (gConfig.sleepTimeoutSec == 0 || idleMs >= slpMs) out.sleepIdleRemainS = 0;
  else out.sleepIdleRemainS = (uint16_t)((slpMs - idleMs) / 1000UL);

  out.page = oledUi.getPage();
  out.face = oledUi.getFace();
  out.menuActive = oledUi.isMenuActive();
  out.dimmed = false;
  out.displayOff = false;
  out.apMode = net.apMode;
  out.chordActive = touchDsp.isChordActive();
  out.chordPct = touchDsp.getChordPct();
  strlcpy(out.chordHint, touchDsp.getChordHint(), sizeof(out.chordHint));
  out.sayText[0] = '\0';

  out.leftCmd  = motion.getLeftCmd();
  out.rightCmd = motion.getRightCmd();
  out.leftPwm  = motion.getLeftPwm();
  out.rightPwm = motion.getRightPwm();
  out.manualDriving = motion.isManualDriving();

  for (int i = 0; i < TOUCH_COUNT; i++) {
    out.touchActive[i] = touchDsp.isActive(i);
    out.touchRaw[i]    = touchDsp.getRaw(i);
    out.touchBase[i]   = touchDsp.getBase(i);
  }
  out.buzzerEnabled   = gConfig.buzzerEnabled;
  out.bleEnabled      = bleCtrl.isEnabled();
  out.bleConnected    = bleCtrl.isConnected();
  out.autoRoamEnabled = gConfig.autoRoamEnabled;
  out.roamMovesToday  = gRoamMovesToday;
  out.roamMaxMovesDay = gConfig.roamMaxMovesDay;
  out.ledD2Duty       = audioLed.getD2Duty();
  out.ledD12Duty = audioLed.getD12Duty();
  rtcClock.snapshot(out.clk);
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  setCpuFrequencyMhz(CPU_ACTIVE_MHZ); // Steady 240 MHz — zero Wi-Fi PLL glitches!

  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  if (cause == ESP_SLEEP_WAKEUP_TOUCHPAD)        gWakeReason = WAKE_TOUCH;
  else if (cause == ESP_SLEEP_WAKEUP_TIMER)      gWakeReason = WAKE_ALARM_TIMER;
  else if (cause == ESP_SLEEP_WAKEUP_UNDEFINED)  gWakeReason = WAKE_POWERON;
  else                                           gWakeReason = WAKE_OTHER;

  Serial.printf("\n[BOOT] %s v%s | Wake: %s\n", NOBY_FW_NAME, NOBY_FW_VERSION, wakeReasonToName(gWakeReason));

  memoryFs.begin();
  memoryFs.loadConfig(gConfig);
  Serial.printf("[SEC] Device PIN: %s | Setup AP Pass: %s\n", gConfig.authPin, gConfig.apPass);
  memoryFs.loadAlarms(gAlarms);
  gWifiCount = memoryFs.loadWifiList(gWifiList, MAX_WIFI_PROFILES);

  gCmdQueue = xQueueCreate(24, sizeof(CommandMsg));
  gNetCmdQueue = xQueueCreate(8, sizeof(uint8_t));

  motion.begin(&gConfig);
  audioLed.begin(&gConfig);
  touchDsp.begin(&gConfig, gWakeReason == WAKE_TOUCH);
  rtcClock.begin(&gConfig, gAlarms);
  netDiag.begin(&gConfig);
  oledUi.begin(&gConfig);
  bleCtrl.begin(&gConfig, gCmdQueue);
  serialCli.begin(&gConfig, gAlarms, gWifiList, &gWifiCount, gCmdQueue);

  gNetStartInAp = !memoryFs.hasSavedWifi(gWifiList, gWifiCount);

  unsigned long now = millis();
  gLastActivityMs = now;
  scheduleNextRoam(now);

  if (gWakeReason == WAKE_ALARM_TIMER) {
    bool shouldResleep = false;
    if (rtcClock.handleTimerWake(shouldResleep)) {
      oledUi.setPage(PAGE_ALARM_RING);
      audioLed.startAlarmBuzzer();
    } else if (shouldResleep) {
      int64_t nextS = rtcClock.secondsUntilNextAlarm();
      if (nextS > 0 && nextS <= 5) {
        delay((unsigned long)nextS * 1000UL);
        if (rtcClock.handleTimerWake(shouldResleep)) {
          oledUi.setPage(PAGE_ALARM_RING);
          audioLed.startAlarmBuzzer();
        } else {
          enterDeepSleepNow();
        }
      } else {
        Serial.printf("[ALM] Woke early (%llds left) — returning to sleep\n", (long long)nextS);
        enterDeepSleepNow();
      }
    } else if (gNetStartInAp) {
      oledUi.setPage(PAGE_SETUP_AP);
    } else {
      oledUi.setPage(gConfig.bootToEyes ? PAGE_FACE : PAGE_CLOCK);
    }
  } else if (gNetStartInAp) {
    oledUi.setPage(PAGE_SETUP_AP);
  } else if (gConfig.bootToEyes) {
    oledUi.setPage(PAGE_FACE);
  } else {
    oledUi.setPage(PAGE_CLOCK);
    oledUi.setWakeSplash(now + WAKE_CLOCK_SPLASH_MS);
    gWakeSplashArmed = true;
  }

  gNetTaskStarted = true;
  xTaskCreatePinnedToCore(netTask, "nettask", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  unsigned long now = millis();

  // Handle USB Serial CLI on Core 1 so it NEVER lags during Wi-Fi scans/speed tests!
  RobotSnapshot curSnap;
  NetSummary curNet;
  portENTER_CRITICAL(&gCrossMux);
  curSnap = gSharedSnap;
  curNet  = gSharedNet;
  portEXIT_CRITICAL(&gCrossMux);
  serialCli.tick(curSnap, curNet);
  bleCtrl.tick(now, curSnap, curNet);

  CommandMsg cmd;
  while (gCmdQueue && xQueueReceive(gCmdQueue, &cmd, 0) == pdTRUE) {
    processCommand(cmd, now);
  }

  if (gSleepPending) {
    gSleepPending = false;
    enterDeepSleepNow();
  }

  if (elapsedMs((uint32_t)now, (uint32_t)gLastCtrlMs) >= CTRL_TICK_MS) {
    gLastCtrlMs = now;
    touchDsp.tick10ms(now);
    TouchGesture g;
    while (touchDsp.popGesture(g)) handleGesture(g, now);

    if (gAlarmTouchActive && !gAlarmTouchHandled && rtcClock.isAlarmRinging()
        && elapsedMs((uint32_t)now, gAlarmTouchStartMs) >= TOUCH_BACK_HOLD_MS) {
      gAlarmTouchHandled = true;
      touchDsp.clearPendingTaps();
      rtcClock.stopAlarm();
      audioLed.stopAlarmBuzzer();
      oledUi.setPage(PAGE_CLOCK);
      oledUi.showToast("Alarm Stopped", 1500);
    }

    bool lapBuzzed = false, alarmTrig = false, alarmAutoStopped = false;
    rtcClock.tick10ms(now, lapBuzzed, alarmTrig, &alarmAutoStopped);
    if (lapBuzzed) audioLed.pulseLap4ms();
    if (alarmTrig) {
      oledUi.setPage(PAGE_ALARM_RING);
      audioLed.startAlarmBuzzer();
      markActive(now);
    }
    if (alarmAutoStopped) {
      audioLed.stopAlarmBuzzer();
      if (oledUi.getPage() == PAGE_ALARM_RING) oledUi.setPage(PAGE_CLOCK);
      oledUi.showToast("Alarm Timed Out", 1500);
    }

    motion.tick10ms(now);
    audioLed.tick10ms(now);
  }

  if (gWakeSplashArmed && oledUi.getPage() == PAGE_CLOCK && !oledUi.isWakeSplashActive(now)) {
    gWakeSplashArmed = false;
    oledUi.setPage(PAGE_FACE);
  }

  // Auto-close OLED menu after 15 s idle
  if (oledUi.isMenuActive() && elapsedMs((uint32_t)now, (uint32_t)gLastActivityMs) >= 15000UL) {
    oledUi.exitMenu();
    gPendingConfirmAct = MA_NONE;
  }

  tickAutoRoam(now, curNet);

  // Burn-in protection: dim static/idle OLED after 60 s even when sleepTimeoutSec == 0
  if (elapsedMs((uint32_t)now, (uint32_t)gLastActivityMs) >= 60000UL
      && !rtcClock.isAlarmRinging() && !motion.isManualDriving()) {
    oledUi.setDimmed(true);
  }

  if (gConfig.sleepTimeoutSec > 0
      && !rtcClock.isAlarmRinging()
      && !rtcClock.swIsRunning()
      && !rtcClock.cdIsRunning()
      && !motion.isManualDriving()
      && !curNet.speedRunning
      && !curNet.apMode) {
    uint32_t idleMs = elapsedMs((uint32_t)now, (uint32_t)gLastActivityMs);
    uint32_t sleepMs = (uint32_t)gConfig.sleepTimeoutSec * 1000UL;
    if (sleepMs > OLED_DIM_LEAD_MS && idleMs >= (sleepMs - OLED_DIM_LEAD_MS) && idleMs < sleepMs) {
      oledUi.setDimmed(true);
    } else if (idleMs >= sleepMs) {
      enterDeepSleepNow();
    }
  }

  if (elapsedMs((uint32_t)now, (uint32_t)gLastOledMs) >= OLED_TICK_MS) {
    gLastOledMs = now;
    RobotSnapshot snap;
    buildSnapshot(now, curNet, snap);
    portENTER_CRITICAL(&gCrossMux);
    gSharedSnap = snap;
    portEXIT_CRITICAL(&gCrossMux);
    oledUi.tick(now, snap, curNet, gAlarms);
  }

  delay(1);
}
