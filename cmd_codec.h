#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Unified Command Parser & Status JSON Builder
// ============================================================================

#include "robot_types.h"
#include <Arduino.h>

// Parse a {"c":"..."} command JSON object into a CommandMsg.
// Supported: drive, stop, happy, face, say, page, sw_tog, sw_lap, sw_rst,
// cd_set, cd_tog, cd_rst, alarmstop, alarmtest, ap, connect, sleep, cal, ntp,
// ping, speedwan. Returns false if no valid/known command was found.
bool parseCommandJson(const char* json, CommandMsg& out);

// Build the full telemetry/status JSON object shared by HTTP, WS, and serial.
String buildStatusJson(const RobotSnapshot& snap, const NetSummary& net);
