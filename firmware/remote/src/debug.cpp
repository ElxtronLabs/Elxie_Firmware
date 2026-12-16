#include "debug.h"

#include <Arduino.h>

#include "ElxiePairing.h"
#include "battery.h"
#include "inputs.h"
#include "radio.h"
#include "remote_config.h"

namespace debug {

static char g_line[32];
static uint8_t g_len = 0;
static unsigned long g_stickUntil = 0, g_stickNext = 0;

void banner() {
  Serial.printf("REMOTE fw %s (built %s %s) stick=%s requirePairing=%d\n", REMOTE_FW_VERSION, __DATE__, __TIME__,
                STICK_ROTATED ? "rotated" : "normal", REQUIRE_PAIRING);
}

// Which way the robot will read the stick, in words (same dead zone as the robot).
static const char* direction(const inputs::Stick& s) {
  const int x = s.x - 512, y = s.y - 512;
  const bool fx = abs(x) > STICK_DEAD, fy = abs(y) > STICK_DEAD;
  if (!fx && !fy) return "centre";
  if (fy && (!fx || abs(y) >= abs(x))) return y > 0 ? "FORWARD" : "BACK";
  return x > 0 ? "RIGHT" : "LEFT";
}

static void command(const char* c) {
  if (!strcmp(c, "info?")) {
    banner();
    char mac[18];
    elxpair::macToString(radio::robotMac(), mac);
    Serial.printf("INFO robot %s linked=%d centre X %d Y %d\n", mac, radio::linked(), inputs::centreX(),
                  inputs::centreY());
  } else if (!strcmp(c, "stick?")) {
    g_stickUntil = millis() + 10000;
    Serial.println("STICK push the stick forward, back, left and right (10 s). Expect FORWARD, BACK, LEFT, RIGHT.");
  } else if (!strcmp(c, "battery?")) {
    const uint16_t mv = battery::readMv();
    Serial.printf("BATTERY %u mV %u%% (raw %u)\n", mv, battery::percent(mv), battery::lastRaw());
  } else if (c[0]) {
    Serial.println("commands: info?  stick?  battery?");
  }
}

void poll() {
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      g_line[g_len] = 0;
      command(g_line);
      g_len = 0;
    } else if (g_len < sizeof(g_line) - 1) {
      g_line[g_len++] = ch;
    }
  }
  if (g_stickUntil && (long)(millis() - g_stickNext) >= 0) {
    g_stickNext = millis() + 200;
    const inputs::Raw r = inputs::read();
    const inputs::Stick s = inputs::toStick(r);
    Serial.printf("STICK raw X %4d Y %4d | sent x %4d y %4d -> %s\n", r.x, r.y, s.x, s.y, direction(s));
    if ((long)(millis() - g_stickUntil) >= 0) {
      g_stickUntil = 0;
      Serial.println("STICK done");
    }
  }
}

}  // namespace debug
