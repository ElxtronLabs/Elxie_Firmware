#include "haptic.h"

#include <math.h>

#include "remote_config.h"

namespace haptic {

static const unsigned long PATTERN_SHORT[] = {100};
static const unsigned long PATTERN_HEARTBEAT[] = {80, 120, 80};
static const unsigned long PATTERN_NOT_PAIRED[] = {400, 150, 400};
static const unsigned long SINE_DURATION_MS = 800;

enum Type { NONE, SEQUENCE, SINE };
static Type g_type = NONE;
static bool g_active = false;
static const unsigned long* g_seq = nullptr;
static uint8_t g_len = 0, g_step = 0;
static bool g_on = false;
static unsigned long g_stepStart = 0, g_sineStart = 0;

void begin() {
  pinMode(PIN_MOTOR, OUTPUT);
  digitalWrite(PIN_MOTOR, LOW);
}

static void sequence(const unsigned long* seq, uint8_t len) {
  if (g_active) return;
  g_type = SEQUENCE;
  g_seq = seq;
  g_len = len;
  g_step = 0;
  g_on = true;
  g_active = true;
  g_stepStart = millis();
  digitalWrite(PIN_MOTOR, HIGH);
}

void shortBuzz() { sequence(PATTERN_SHORT, sizeof(PATTERN_SHORT) / sizeof(PATTERN_SHORT[0])); }
void heartbeat() { sequence(PATTERN_HEARTBEAT, sizeof(PATTERN_HEARTBEAT) / sizeof(PATTERN_HEARTBEAT[0])); }
void notPaired() { sequence(PATTERN_NOT_PAIRED, sizeof(PATTERN_NOT_PAIRED) / sizeof(PATTERN_NOT_PAIRED[0])); }

void sine() {
  if (g_active) return;
  g_type = SINE;
  g_active = true;
  g_sineStart = millis();
}

void update() {
  if (!g_active) return;
  if (g_type == SEQUENCE) {
    if (millis() - g_stepStart < g_seq[g_step]) return;
    g_step++;
    if (g_step >= g_len) {
      stop();
      return;
    }
    g_on = !g_on;
    digitalWrite(PIN_MOTOR, g_on ? HIGH : LOW);
    g_stepStart = millis();
  } else if (g_type == SINE) {
    const unsigned long elapsed = millis() - g_sineStart;
    if (elapsed >= SINE_DURATION_MS) {
      analogWrite(PIN_MOTOR, 0);
      g_active = false;
      g_type = NONE;
      return;
    }
    const float shaped = sin(PI * (float)elapsed / (float)SINE_DURATION_MS);
    analogWrite(PIN_MOTOR, (int)(shaped * PWM_MAX));
  }
}

bool active() { return g_active; }

void stop() {
  digitalWrite(PIN_MOTOR, LOW);
  g_active = false;
  g_type = NONE;
}

void blockUntilDone() {
  while (g_active) {
    update();
    yield();
  }
}

}  // namespace haptic
