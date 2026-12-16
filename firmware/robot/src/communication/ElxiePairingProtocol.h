// Elxie robot <-> remote pairing over ESP-NOW (Stage 5).
// SAME FILE in: remote/firmware/src/ElxiePairingProtocol.h (remote, ESP8266; the remote testbench uses it too)
//               src/communication/ElxiePairingProtocol.h (robot, ESP32-S3)
//
//   robot  --BEACON (broadcast, every 200 ms while pairing)-->  remote
//   remote --REQUEST (to the beacon's sender)----------------->  robot   (remote's own MAC)
//   robot  --CONFIRM (to the remote)-------------------------->  remote  (robot saved the remote)
//   remote saves the robot's MAC when CONFIRM arrives.
//
//   remote --STATUS "ELXS" (to its paired robot, every 2 s)-->  robot   (remote battery)
//   remote --INFO   "ELXI" (to its paired robot, every 10 s)-> robot   (remote firmware + settings)
//
// Lengths differ from the normal packets (remote->robot 7 bytes, robot->remote 1 byte),
// so old firmware ignores them.
#pragma once
#include <stdint.h>
#include <string.h>

#define ELX_PAIR_VERSION 1

typedef struct __attribute__((packed)) {
  char magic[4];      // "ELXB"
  uint8_t version;    // ELX_PAIR_VERSION
  uint8_t mac[6];     // robot's ESP-NOW (Wi-Fi STA) MAC
  char name[8];       // robot name, not 0-terminated if 8 chars
} ElxPairBeacon;      // 19 bytes

typedef struct __attribute__((packed)) {
  char magic[4];      // "ELXR" request (remote -> robot) or "ELXK" confirm (robot -> remote)
  uint8_t version;
  uint8_t mac[6];     // sender's own MAC
} ElxPairMsg;         // 11 bytes

static inline bool elxPairIs(const uint8_t* data, int len, const char* magic, int wantLen) {
  return len == wantLen && memcmp(data, magic, 4) == 0 && data[4] == ELX_PAIR_VERSION;
}
static inline bool elxMacValid(const uint8_t* m) {
  bool allZero = true, allFF = true;
  for (int i = 0; i < 6; ++i) {
    if (m[i] != 0x00) allZero = false;
    if (m[i] != 0xFF) allFF = false;
  }
  return !allZero && !allFF && !(m[0] & 0x01);  // unicast address
}

// ---------------------------------------------------------------- remote battery status
// remote --STATUS (to its paired robot, every 2 s)--> robot. 8 bytes, so the robot's
// 7-byte joystick packet and the pairing packets are never confused with it.
typedef struct __attribute__((packed)) {
  char magic[4];      // "ELXS"
  uint8_t version;    // ELX_PAIR_VERSION
  uint16_t battMv;    // remote battery voltage, millivolts (little-endian)
  uint8_t battPct;    // 0..100 from elxLiIonPercent()
} ElxRemoteStatus;    // 8 bytes

// ---------------------------------------------------------------- remote firmware info
// remote --INFO (to its paired robot, at start and every 10 s)--> robot. 24 bytes, so it is
// never confused with the other packets; older robots ignore it. The robot prints it, so a
// remote and a robot flashed from different downloads show up at once in the serial log.
typedef struct __attribute__((packed)) {
  char magic[4];      // "ELXI"
  uint8_t version;    // ELX_PAIR_VERSION
  char fw[16];        // remote firmware version, e.g. "2026.12.15", 0-terminated if shorter
  uint8_t stickRotated;  // STICK_ROTATED setting (0 = stick mounted straight)
  uint8_t centreX4;   // measured stick centre / 4 (0..255)
  uint8_t centreY4;
} ElxRemoteInfo;      // 24 bytes

// State of charge of ONE Li-ion cell (18650) from its resting voltage, in %.
// Piecewise-linear over a typical discharge curve (voltage is not linear in charge).
static inline uint8_t elxLiIonPercent(uint16_t cellMv) {
  static const uint16_t mv[] = {3300, 3500, 3600, 3680, 3730, 3770, 3800, 3830, 3870, 3920, 3980, 4060, 4200};
  static const uint8_t pct[] = {0, 3, 6, 10, 15, 25, 35, 45, 55, 65, 75, 87, 100};
  const int n = sizeof(mv) / sizeof(mv[0]);
  if (cellMv <= mv[0]) return 0;
  if (cellMv >= mv[n - 1]) return 100;
  for (int i = 1; i < n; ++i) {
    if (cellMv <= mv[i]) {
      return (uint8_t)(pct[i - 1] + (int32_t)(pct[i] - pct[i - 1]) * (cellMv - mv[i - 1]) / (mv[i] - mv[i - 1]));
    }
  }
  return 100;
}

// Straight-line percent between two calibrated points (mV at 100 %, mV at lowPct),
// continued with the same slope below lowPct, clamped to 0..100.
static inline uint8_t elxLinearPercent(uint16_t mv, uint16_t fullMv, uint16_t lowMv, uint8_t lowPct) {
  if (fullMv <= lowMv) return 0;
  const int32_t p = (int32_t)lowPct + ((int32_t)mv - lowMv) * (100 - lowPct) / ((int32_t)fullMv - lowMv);
  return (uint8_t)(p < 0 ? 0 : (p > 100 ? 100 : p));
}
