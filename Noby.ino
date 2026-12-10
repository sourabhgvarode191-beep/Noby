/*
 * ============================================================================
 *  NobyOS 2.0 — Ground-Up Firmware Redesign for Noby ESP32 Robot
 *
 *  Board      : ESP32 Dev Module (esp32:esp32:esp32)
 *  Partition  : Minimal SPIFFS (1.9MB APP with OTA / 128KB LittleFS)
 *  Libraries  : Adafruit GFX Library, Adafruit SSD1306 (+ ESP32 Core)
 *
 *  Core 1 (Arduino loop) : 100 Hz Touch DSP + Motor Physics + Audio/LED Synth
 *                          20 Hz Cognitive Engine (RL + 5 Modes)
 *                          ~28 FPS 400kHz I2C OLED Vector Eyes + Small-Text HUD
 *  Core 0 (FreeRTOS task): Wi-Fi AP+STA, Captive DNS, mDNS, HTTP + WebSocket,
 *                          LittleFS Persistence & USB Serial CLI
 * ============================================================================
 */

#include "config.h"
#include "robot_types.h"
#include "memory_fs.h"
#include "touch_dsp.h"
#include "motion_engine.h"
#include "audio_led.h"
#include "oled_ui.h"
#include "brain_ai.h"
#include "net_cockpit.h"
#include "groq_ai.h"
#include "serial_cli.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

static RobotConfig   gConfig;
static QueueHandle_t gCmdQueue = nullptr;

static RobotSnapshot gSharedSnap;
static NetSummary    gSharedNet;
static portMUX_TYPE  gCrossMux = portMUX_INITIALIZER_UNLOCKED;

// Race-free macro handoff from Core 0 (LittleFS) -> Core 1 (MotionEngine)
static MacroDef      gPendingMacro;
static bool          gPendingMacroLoop = false;
static volatile bool gPendingMacroReady = false;

static unsigned long gLastCtrlMs  = 0;
static unsigned long gLastBrainMs = 0;
static unsigned long gLastOledMs  = 0;
static unsigned long gCtrlCount   = 0;
static unsigned long gCtrlWinMs   = 0;
static uint16_t      gCtrlHz      = 0;

// ============================================================================
//  Core 0 Task: Network, WebSockets, LittleFS Persistence & USB Serial Shell
// ============================================================================
static void netAndStorageTask(void* param) {
  (void)param;
  unsigned long lastSaveCheck = millis();

  for (;;) {
    unsigned long now = millis();

    RobotSnapshot snapCopy;
    portENTER_CRITICAL(&gCrossMux);
    snapCopy = gSharedSnap;
    portEXIT_CRITICAL(&gCrossMux);

    netCockpit.tick(now, snapCopy);

    NetSummary netInfo;
    netCockpit.getNetSummary(netInfo);
    portENTER_CRITICAL(&gCrossMux);
    gSharedNet = netInfo;
    portEXIT_CRITICAL(&gCrossMux);

    serialCli.tick(snapCopy, netInfo);

    // Handle deferred LittleFS journal writes
    char jk[16], jd[64];
    if (brain.popPendingJournal(jk, sizeof(jk), jd, sizeof(jd))) {
      memoryFs.appendJournal(jk, jd);
    }

    // Handle deferred LittleFS macro loads
    char mName[24];
    bool mLoop = false;
    if (!gPendingMacroReady && brain.popPendingMacroLoad(mName, sizeof(mName), mLoop)) {
      MacroDef tmp;
      if (memoryFs.loadMacro(mName, tmp)) {
        portENTER_CRITICAL(&gCrossMux);
        gPendingMacro      = tmp;
        gPendingMacroLoop  = mLoop;
        gPendingMacroReady = true;
        portEXIT_CRITICAL(&gCrossMux);
      } else {
        CommandMsg msg{};
        msg.type = CMD_SAY;
        snprintf(msg.text, sizeof(msg.text), "No macro: %s", mName);
        msg.i1 = 2000; msg.i2 = FACE_SAD;
        xQueueSend(gCmdQueue, &msg, 0);
      }
    }

    // Config save when changed
    if (brain.consumeConfigDirty()) {
      memoryFs.saveConfig(gConfig);
    }

    // Brain weights/stats periodic autosave (every 45 s if dirty)
    if (now - lastSaveCheck >= BRAIN_AUTOSAVE_MS) {
      lastSaveCheck = now;
      if (brain.consumeBrainDirty()) {
        memoryFs.saveBrain(brain.getBlob());
      }
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

// ============================================================================
//  SETUP (runs on Core 1)
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.printf("\n======== %s %s Awakening ========\n", NOBY_FW_NAME, NOBY_FW_VERSION);

  // 1. Mount LittleFS & load configuration + seed factory macros
  memoryFs.begin();
  memoryFs.loadConfig(gConfig);
  memoryFs.seedDefaultMacros();

  // 2. Initialize real-time hardware subsystems
  audioLed.begin(&gConfig);
  motion.begin(&gConfig);
  oledUi.begin(&gConfig);

  String macroList[8];
  int macroCnt = memoryFs.listMacros(macroList, 8);
  oledUi.setMacroNames(macroList, macroCnt);

  oledUi.showBootScreen("Booting subsystems...", "AP: Noby / noby.local");

  touchDsp.begin(&gConfig);
  brain.begin(&gConfig);

  // 3. Create inter-core command queue & start Network/AI/FS on Core 0
  gCmdQueue = xQueueCreate(24, sizeof(CommandMsg));
  netCockpit.begin(&gConfig, gCmdQueue);
  groqAi.begin(&gConfig, gCmdQueue);
  serialCli.begin(&gConfig, gCmdQueue);

  NetSummary netInit;
  netCockpit.getNetSummary(netInit);
  portENTER_CRITICAL(&gCrossMux);
  gSharedNet = netInit;
  portEXIT_CRITICAL(&gCrossMux);

  // Show boot IP clearly on OLED small text before switching to live face
  char ipLine[24];
  snprintf(ipLine, sizeof(ipLine), "IP: %s", netInit.apIp);
  oledUi.showBootScreen(ipLine, "Type 'help' on USB");

  audioLed.playSound(SND_WAKE);
  audioLed.setPattern(LED_PAT_BREATH);
  oledUi.say("NobyOS 2.0 Ready!", 2400, FACE_AWAKE);

  xTaskCreatePinnedToCore(
    netAndStorageTask,
    "NetStorage",
    10240,
    nullptr,
    1,
    nullptr,
    0   // Core 0
  );

  unsigned long now = millis();
  gLastCtrlMs  = now;
  gLastBrainMs = now;
  gLastOledMs  = now;
  gCtrlWinMs   = now;

  Serial.println("[SYS] Dual-core engine live. Type 'help' for Serial CLI.");
}

// ============================================================================
//  LOOP (Core 1 — Real-Time Robot Engine)
// ============================================================================
void loop() {
  unsigned long now = millis();

  // ---- 100 Hz Real-Time Control Tick ----
  if (now - gLastCtrlMs >= CTRL_TICK_MS) {
    gLastCtrlMs = now;

    // Drain commands from WebSocket / REST / Serial
    CommandMsg cmd;
    while (gCmdQueue && xQueueReceive(gCmdQueue, &cmd, 0) == pdTRUE) {
      brain.dispatchCommand(cmd, now);
    }

    // Start any LittleFS macro loaded asynchronously by Core 0
    if (gPendingMacroReady) {
      MacroDef mCopy;
      bool lp = false;
      portENTER_CRITICAL(&gCrossMux);
      mCopy = gPendingMacro;
      lp    = gPendingMacroLoop;
      gPendingMacroReady = false;
      portEXIT_CRITICAL(&gCrossMux);
      motion.startMacro(mCopy, lp);
    }

    touchDsp.tick10ms(now);
    TouchGesture g;
    while (touchDsp.popGesture(g)) {
      brain.handleGesture(g, now);
    }

    motion.tick10ms(now);
    audioLed.tick10ms(now);

    gCtrlCount++;
    if (now - gCtrlWinMs >= 1000UL) {
      gCtrlHz    = (uint16_t)gCtrlCount;
      gCtrlCount = 0;
      gCtrlWinMs = now;
    }
  }

  // ---- 20 Hz Cognitive & Snapshot Tick ----
  if (now - gLastBrainMs >= BRAIN_TICK_MS) {
    gLastBrainMs = now;
    brain.tick50ms(now);

    RobotSnapshot snap;
    brain.copySnapshot(snap, gCtrlHz, oledUi.getFps());
    portENTER_CRITICAL(&gCrossMux);
    gSharedSnap = snap;
    portEXIT_CRITICAL(&gCrossMux);
  }

  // ---- ~28 FPS OLED Display Tick ----
  if (now - gLastOledMs >= OLED_TICK_MS) {
    gLastOledMs = now;
    RobotSnapshot snapCopy;
    NetSummary netCopy;
    portENTER_CRITICAL(&gCrossMux);
    snapCopy = gSharedSnap;
    netCopy  = gSharedNet;
    portEXIT_CRITICAL(&gCrossMux);
    oledUi.tick35ms(now, snapCopy, netCopy);
  }

  vTaskDelay(pdMS_TO_TICKS(1));
}
