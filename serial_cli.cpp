#include "serial_cli.h"
#include "memory_fs.h"
#include "net_cockpit.h"
#include "groq_ai.h"
#include <string.h>

SerialCli serialCli;

void SerialCli::begin(RobotConfig* cfg, QueueHandle_t cmdQueue) {
  _cfg  = cfg;
  _cmdQ = cmdQueue;
  _len  = 0;
}

void SerialCli::sendCmd(const CommandMsg& cmd) {
  if (_cmdQ) xQueueSend(_cmdQ, &cmd, 0);
}

void SerialCli::printHelp() {
  Serial.println(
    "\n--- NobyOS 2.0 Serial Shell ---\n"
    "  help                        Show commands\n"
    "  status                      System, sensors & AI summary\n"
    "  say <text>                  Show text on OLED screen\n"
    "  ask <prompt>                Talk to Noby via Groq AI (qwen/qwen3.8-27b)\n"
    "  aimacro <description>       Generate & run choreography via Groq AI\n"
    "  mode <cmp|exp|snt|gam|mcr>  Switch robot mode\n"
    "  face <name>                 Set face (happy,love,angry,cool,alert,...)\n"
    "  page <0..4>                 Switch OLED page (Face/Net/Brain/IO/Menu)\n"
    "  drive <L> <R> [ms]          Tank test (-100..100)\n"
    "  stop                        Emergency motor stop\n"
    "  beep <hz> <ms>              Play synth tone\n"
    "  rtttl <happy|fanfare|...>   Play melody\n"
    "  macro list | macro run <nm> List or run LittleFS choreography\n"
    "  reward <+1|-1>              Train RL brain\n"
    "  cal                         Calibrate capacitive touch\n"
    "  trim <A> <B>                Set motor L/R trim (-30..30%)\n"
    "  hud <on|off>                Toggle OLED small-text HUD\n"
    "  wifi <ssid> <pass>          Join Wi-Fi STA (+ noby.local)\n"
    "  journal                     Show recent journal entries\n"
    "  reset                       Reset brain policy weights\n"
  );
}

void SerialCli::printStatus(const RobotSnapshot& s, const NetSummary& net) {
  Serial.printf("[STAT] Mode=%s Mood=%s Face=%s Page=%u FPS=%u Heap=%uB\n",
                modeToName(s.mode), moodToName(s.mood), faceToName(s.face),
                (unsigned)s.oledPage, s.oledFps, (unsigned)s.freeHeap);
  Serial.printf("       AP=%s STA=%s WS=%u IMU=%s GroqAI=%s (%s)\n",
                net.apIp, net.staConnected ? net.staIp : "none",
                net.wsClients, s.imuPresent ? "OK" : "NO",
                net.groqReady ? "READY" : "OFFLINE", net.groqStatus);
  Serial.printf("       Motors L=%d(pwm %u) R=%d(pwm %u) | Touch=[%u,%u,%u,%u] Int=[%u,%u,%u,%u]%%\n",
                s.leftCmd, s.leftPwm, s.rightCmd, s.rightPwm,
                s.touchRaw[0], s.touchRaw[1], s.touchRaw[2], s.touchRaw[3],
                s.touchIntensity[0], s.touchIntensity[1], s.touchIntensity[2], s.touchIntensity[3]);
  Serial.printf("       Soul H=%.2f C=%.2f E=%.2f Af=%.2f An=%.2f F=%.2f B=%.2f L=%.2f\n",
                s.happiness, s.curiosity, s.energy, s.affection,
                s.anger, s.fear, s.boredom, s.loneliness);
  Serial.printf("       Brain Steps=%lu Int=%lu HiScore=%u Why='%s'\n",
                (unsigned long)s.trainSteps, (unsigned long)s.lifetimeInteractions,
                s.gameHighScore, s.lastActionWhy);
}

static FaceExpr parseFaceName(const char* s) {
  for (int i = 0; i < FACE_COUNT; i++) {
    if (strcasecmp(s, faceToName((FaceExpr)i)) == 0) return (FaceExpr)i;
  }
  return FACE_NEUTRAL;
}

void SerialCli::execLine(char* line, const RobotSnapshot& snap, const NetSummary& net) {
  while (*line == ' ') line++;
  if (!*line) return;

  if (strcasecmp(line, "help") == 0 || strcmp(line, "?") == 0) {
    printHelp();
  } else if (strcasecmp(line, "status") == 0) {
    printStatus(snap, net);
  } else if (strncasecmp(line, "say ", 4) == 0) {
    CommandMsg m{}; m.type = CMD_SAY;
    strlcpy(m.text, line + 4, sizeof(m.text));
    m.i1 = 3500; m.i2 = 255;
    sendCmd(m);
    Serial.printf("[CLI] OLED say: %s\n", m.text);
  } else if (strncasecmp(line, "ask ", 4) == 0) {
    if (groqAi.enqueueChat(line + 4, snap)) {
      Serial.println("[CLI] Sent to Groq qwen/qwen3.8-27b...");
    } else {
      Serial.println("[CLI] Groq unavailable (join Wi-Fi STA first).");
    }
  } else if (strncasecmp(line, "aimacro ", 8) == 0) {
    if (groqAi.enqueueMacroGen(line + 8, snap)) {
      Serial.println("[CLI] Generating choreography via Groq AI...");
    } else {
      Serial.println("[CLI] Groq unavailable (join Wi-Fi STA first).");
    }
  } else if (strncasecmp(line, "mode ", 5) == 0) {
    const char* arg = line + 5;
    CommandMsg m{}; m.type = CMD_SET_MODE;
    if (strncasecmp(arg, "cmp", 3) == 0 || strcasecmp(arg, "companion") == 0) m.i1 = MODE_COMPANION;
    else if (strncasecmp(arg, "exp", 3) == 0 || strcasecmp(arg, "explorer") == 0) m.i1 = MODE_EXPLORER;
    else if (strncasecmp(arg, "snt", 3) == 0 || strcasecmp(arg, "sentry") == 0) m.i1 = MODE_SENTRY;
    else if (strncasecmp(arg, "gam", 3) == 0 || strcasecmp(arg, "game") == 0) m.i1 = MODE_GAME;
    else if (strncasecmp(arg, "mcr", 3) == 0 || strcasecmp(arg, "macro") == 0) m.i1 = MODE_MACRO;
    else m.i1 = atoi(arg);
    sendCmd(m);
  } else if (strncasecmp(line, "face ", 5) == 0) {
    CommandMsg m{}; m.type = CMD_SET_FACE;
    m.i1 = parseFaceName(line + 5);
    m.i2 = 2500;
    sendCmd(m);
  } else if (strncasecmp(line, "page ", 5) == 0) {
    CommandMsg m{}; m.type = CMD_SET_PAGE;
    m.i1 = atoi(line + 5);
    sendCmd(m);
  } else if (strncasecmp(line, "drive ", 6) == 0) {
    int l = 0, r = 0, ms = 600;
    sscanf(line + 6, "%d %d %d", &l, &r, &ms);
    CommandMsg m{}; m.type = CMD_RAW_TANK;
    m.i1 = clampI(l, -100, 100);
    m.i2 = clampI(r, -100, 100);
    m.f1 = (float)clampI(ms, 50, 10000);
    sendCmd(m);
  } else if (strcasecmp(line, "stop") == 0) {
    CommandMsg m{}; m.type = CMD_STOP; sendCmd(m);
  } else if (strncasecmp(line, "beep ", 5) == 0) {
    int hz = 1800, ms = 120;
    sscanf(line + 5, "%d %d", &hz, &ms);
    CommandMsg m{}; m.type = CMD_PLAY_TONE; m.i1 = hz; m.i2 = ms; sendCmd(m);
  } else if (strncasecmp(line, "rtttl ", 6) == 0) {
    CommandMsg m{}; m.type = CMD_PLAY_RTTTL;
    strlcpy(m.text, line + 6, sizeof(m.text));
    sendCmd(m);
  } else if (strcasecmp(line, "macro list") == 0) {
    String names[MAX_MACRO_LIST];
    int n = memoryFs.listMacros(names, MAX_MACRO_LIST);
    Serial.printf("[MACRO] %d stored:\n", n);
    for (int i = 0; i < n; i++) Serial.printf("  - %s\n", names[i].c_str());
  } else if (strncasecmp(line, "macro run ", 10) == 0) {
    CommandMsg m{}; m.type = CMD_RUN_MACRO;
    strlcpy(m.text, line + 10, sizeof(m.text));
    sendCmd(m);
  } else if (strncasecmp(line, "reward ", 7) == 0) {
    CommandMsg m{}; m.type = CMD_REWARD;
    m.f1 = (float)atof(line + 7);
    sendCmd(m);
  } else if (strcasecmp(line, "cal") == 0) {
    CommandMsg m{}; m.type = CMD_CALIBRATE_TOUCH; sendCmd(m);
  } else if (strncasecmp(line, "trim ", 5) == 0 && _cfg) {
    int a = 0, b = 0;
    sscanf(line + 5, "%d %d", &a, &b);
    _cfg->motorTrimA = (int8_t)clampI(a, -30, 30);
    _cfg->motorTrimB = (int8_t)clampI(b, -30, 30);
    memoryFs.saveConfig(*_cfg);
    Serial.printf("[CFG] Trim saved: A=%d%% B=%d%%\n", _cfg->motorTrimA, _cfg->motorTrimB);
  } else if (strncasecmp(line, "hud ", 4) == 0 && _cfg) {
    _cfg->hudEnabled = (strcasecmp(line + 4, "on") == 0 || strcmp(line + 4, "1") == 0);
    memoryFs.saveConfig(*_cfg);
    Serial.printf("[CFG] HUD %s\n", _cfg->hudEnabled ? "ON" : "OFF");
  } else if (strncasecmp(line, "wifi ", 5) == 0 && _cfg) {
    char s[33] = {0}, p[65] = {0};
    if (sscanf(line + 5, "%32s %64s", s, p) >= 1) {
      strlcpy(_cfg->staSsid, s, sizeof(_cfg->staSsid));
      strlcpy(_cfg->staPass, p, sizeof(_cfg->staPass));
      memoryFs.saveConfig(*_cfg);
      netCockpit.reconnectSta();
    }
  } else if (strcasecmp(line, "journal") == 0) {
    Serial.println(memoryFs.readJournalTail(2048));
  } else if (strcasecmp(line, "reset") == 0) {
    CommandMsg m{}; m.type = CMD_RESET_BRAIN; sendCmd(m);
  } else {
    Serial.println("[CLI] Unknown cmd. Type 'help'.");
  }
}

void SerialCli::tick(const RobotSnapshot& snap, const NetSummary& net) {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (_len > 0) {
        _line[_len] = '\0';
        execLine(_line, snap, net);
        _len = 0;
      }
    } else if (_len + 1 < sizeof(_line) && (uint8_t)c >= 32) {
      _line[_len++] = c;
    }
  }
}
