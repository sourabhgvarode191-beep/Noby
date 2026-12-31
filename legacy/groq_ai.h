#pragma once

// ============================================================================
//  NobyOS 2.0 — Groq Cloud AI Engine (qwen/qwen3.8-27b over TLS on Core 0)
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

enum AiReqType : uint8_t {
  AI_REQ_CHAT = 0,
  AI_REQ_THOUGHT,
  AI_REQ_MACRO
};

struct AiRequest {
  AiReqType type;
  char      prompt[160];
  char      mood[16];
  char      mode[16];
  uint8_t   hapPct;
  uint8_t   curPct;
  uint8_t   engPct;
  uint8_t   angPct;
};

class GroqAi {
public:
  void begin(RobotConfig* cfg, QueueHandle_t cmdQueue);

  bool isReady() const;
  bool isBusy()  const { return _busy; }

  bool enqueueChat(const char* prompt, const RobotSnapshot& snap);
  bool enqueueThought(const char* triggerEvent, const RobotSnapshot& snap);
  bool enqueueMacroGen(const char* description, const RobotSnapshot& snap);

  void copyStatus(bool& ready, bool& busy, char* statusOut, size_t sLen,
                  char* replyOut, size_t rLen, uint32_t& replySeq) const;

private:
  RobotConfig*  _cfg  = nullptr;
  QueueHandle_t _cmdQ = nullptr;
  QueueHandle_t _aiQ  = nullptr;

  volatile bool _busy = false;
  char     _status[24] = "Offline";
  char     _lastReply[192] = "";
  uint32_t _replySeq = 0;
  unsigned long _lastThoughtReqMs = 0;

  // Compact 3-turn rolling chat memory
  static const int HIST_TURNS = 3;
  char    _histUser[HIST_TURNS][140];
  char    _histAsst[HIST_TURNS][140];
  uint8_t _histCount = 0;

  static void workerEntry(void* param);
  void workerLoop();
  void processRequest(const AiRequest& req);
  bool callGroqApi(const String& payload, String& contentOut, int& httpCodeOut);
  void handleChatOrThoughtResult(const AiRequest& req, const String& innerJson, unsigned long latencyMs);
  void handleMacroGenResult(const String& innerJson, unsigned long latencyMs);
  void recordChatTurn(const char* userMsg, const char* asstMsg);
  void setStatus(const char* st, const char* reply = nullptr);
  void sendCmd(const CommandMsg& cmd);
};

extern GroqAi groqAi;
