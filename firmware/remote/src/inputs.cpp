#include "inputs.h"

#include <Arduino.h>

#include "remote_config.h"

namespace inputs {

static int g_cx = 512, g_cy = 512;

int readMux(uint8_t channel) {
  digitalWrite(MUX_S0, channel & 0x01);
  digitalWrite(MUX_S1, (channel >> 1) & 0x01);
  digitalWrite(MUX_S2, (channel >> 2) & 0x01);
  delayMicroseconds(50);
  // The D1 Mini's A0 has its own resistor divider, so the ADC needs time to let go of the
  // previous channel: the first reading can still carry part of it (pushing the stick forward
  // used to leak into X and steer right). Throw it away and use the second one.
  analogRead(MUX_COM);
  delayMicroseconds(50);
  return analogRead(MUX_COM);
}

// Real stick centre: sticks rarely rest at exactly 512. Average it at power-on (stick
// untouched); if it is far off, someone was holding the stick, so keep 512.
static void measureCentre() {
  long sx = 0, sy = 0;
  for (int i = 0; i < 32; ++i) {
    sx += readMux(CH_X);
    sy += readMux(CH_Y);
    delay(2);
  }
  const int cx = (int)(sx / 32), cy = (int)(sy / 32);
  if (abs(cx - 512) <= CENTRE_MAX_OFFSET) g_cx = cx;
  if (abs(cy - 512) <= CENTRE_MAX_OFFSET) g_cy = cy;
  Serial.printf("[STICK] centre X %d Y %d (measured %d %d)\n", g_cx, g_cy, cx, cy);
}

void begin() {
  pinMode(MUX_S0, OUTPUT);
  pinMode(MUX_S1, OUTPUT);
  pinMode(MUX_S2, OUTPUT);
  pinMode(PIN_SW, INPUT_PULLUP);
  pinMode(PIN_BTN1, INPUT_PULLUP);
  pinMode(PIN_BTN2, INPUT_PULLUP);
  measureCentre();
}

Raw read() {
  Raw r;
  r.x = readMux(CH_X);
  r.y = readMux(CH_Y);
  r.sw = digitalRead(PIN_SW) == LOW;
  r.btn1 = digitalRead(PIN_BTN1) == LOW;
  r.btn2 = digitalRead(PIN_BTN2) == LOW;
  return r;
}

Stick toStick(const Raw& r) {
  const int dx = r.x - g_cx;  // real centre -> 0
  const int dy = r.y - g_cy;
#if STICK_ROTATED
  const int turn = -dy, fwd = -dx;
#else
  const int turn = dx, fwd = dy;
#endif
  Stick s;
  s.x = (int16_t)constrain(512 + turn, 0, 1023);
  s.y = (int16_t)constrain(512 + fwd, 0, 1023);
  return s;
}

int centreX() { return g_cx; }
int centreY() { return g_cy; }

}  // namespace inputs
