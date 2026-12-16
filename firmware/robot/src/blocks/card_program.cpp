#include "card_program.h"

#include <stdio.h>
#include <string.h>

#include "vm/program.h"

namespace cardprog {

namespace {

enum : uint8_t { FORWARD = 3, BACK, LEFT, RIGHT, SPIN, WAIT_CARD, BEEP, LIGHTS, HAPPY };

const char* const kNames[] = {"Forward", "Back", "Turn left", "Turn right", "Spin",
                              "Wait",    "Beep", "Lights",    "Happy"};

struct Writer {
  uint8_t* p;
  size_t cap, n = 0;
  bool ok = true;
  void u8(uint8_t v) {
    if (n >= cap) ok = false;
    else p[n++] = v;
  }
  void u16(uint16_t v) {
    u8(v & 0xFF);
    u8(v >> 8);
  }
  void push(int32_t v) {
    if (v >= -128 && v <= 127) {
      u8(elx::OP_PUSH_I8);
      u8((uint8_t)(int8_t)v);
    } else if (v >= -32768 && v <= 32767) {
      u8(elx::OP_PUSH_I16);
      u16((uint16_t)(int16_t)v);
    } else {
      pushF((float)v);
    }
  }
  void pushF(float f) {
    uint8_t b[4];
    memcpy(b, &f, 4);  // little-endian on the ESP32 and on PCs
    u8(elx::OP_PUSH_F32);
    for (uint8_t i = 0; i < 4; ++i) u8(b[i]);
  }
  void sys(uint8_t id) {
    u8(elx::OP_SYS);
    u8(id);
  }
};

}  // namespace

const char* stepName(uint8_t code) { return code >= FORWARD && code <= HAPPY ? kNames[code - FORWARD] : "?"; }

size_t build(const uint8_t* steps, uint8_t count, uint8_t* out, size_t cap, uint8_t driveSpeed, uint8_t driveSecs) {
  namespace en = elx::enums;
  if (count == 0) return 0;

  // Strings: "1 Forward", "2 Spin", ... shown on the face as each step starts.
  char strings[640];
  uint16_t strOff[32];
  size_t sLen = 0;
  if (count > 32) return 0;
  for (uint8_t i = 0; i < count; ++i) {
    if (steps[i] < FORWARD || steps[i] > HAPPY) return 0;
    strOff[i] = (uint16_t)sLen;
    int w = snprintf(strings + sLen, sizeof strings - sLen, "%u %s", (unsigned)(i + 1), stepName(steps[i]));
    if (w < 0 || sLen + (size_t)w + 1 > sizeof strings) return 0;
    sLen += (size_t)w + 1;  // keep the NUL
  }

  // Code
  uint8_t code[1024];
  Writer c{code, sizeof code};
  for (uint8_t i = 0; i < count; ++i) {
    c.push(strOff[i]);
    c.sys(elx::SYS_SHOW_TEXT);
    switch (steps[i]) {
      case FORWARD:
      case BACK:
        c.push(steps[i] == FORWARD ? en::drive::FORWARD : en::drive::BACKWARD);
        c.push(driveSpeed);
        c.push(driveSecs);
        c.sys(elx::SYS_DRIVE_TIMED);
        break;
      case LEFT:
      case RIGHT:
        c.push(steps[i] == LEFT ? en::turn::LEFT : en::turn::RIGHT);
        c.push(90);
        c.sys(elx::SYS_TURN_DEGREES);
        break;
      case SPIN:
        c.push(en::turn::RIGHT);
        c.push(360);
        c.sys(elx::SYS_TURN_DEGREES);
        break;
      case WAIT_CARD:
        c.push(1);
        c.u8(elx::OP_WAIT);
        break;
      case BEEP:
        c.push(en::sound::BEEP);
        c.sys(elx::SYS_PLAY_SOUND);
        break;
      case LIGHTS:
        c.push(en::effect::BLINK);
        c.pushF((float)0xFFFFFF);  // white
        c.sys(elx::SYS_LIGHT_EFFECT);
        c.push(1);
        c.u8(elx::OP_WAIT);
        c.sys(elx::SYS_LIGHTS_OFF);
        break;
      case HAPPY:
        c.push(en::emotion::HAPPY);
        c.sys(elx::SYS_REACT);
        break;
    }
    c.pushF(0.3f);  // short pause so each step is easy to see
    c.u8(elx::OP_WAIT);
  }
  c.sys(elx::SYS_STOP_MOTORS);
  c.sys(elx::SYS_LIGHTS_OFF);
  c.u8(elx::OP_END);
  if (!c.ok) return 0;

  // Image: header, 1 script ("when program starts"), code, strings, CRC-32
  Writer w{out, cap};
  w.u8('E');
  w.u8('L');
  w.u8('X');
  w.u8('B');
  w.u8(elx::BYTECODE_VERSION);
  w.u8(0);  // lists
  w.u8(1);  // scripts
  w.u8(0);  // variables
  w.u16((uint16_t)c.n);
  w.u16((uint16_t)sLen);
  const char name[16] = "Card program";
  for (uint8_t i = 0; i < 16; ++i) w.u8((uint8_t)name[i]);
  w.u8(elx::EV_START);
  w.u8(0);
  w.u16(0);
  for (size_t i = 0; i < c.n; ++i) w.u8(code[i]);
  for (size_t i = 0; i < sLen; ++i) w.u8((uint8_t)strings[i]);
  if (!w.ok) return 0;
  const uint32_t crc = elx::crc32(out, w.n);
  w.u8(crc & 0xFF);
  w.u8((crc >> 8) & 0xFF);
  w.u8((crc >> 16) & 0xFF);
  w.u8(crc >> 24);
  if (!w.ok || w.n > elx::LIMIT_MAX_PROGRAM_BYTES) return 0;
  return w.n;
}

}  // namespace cardprog
