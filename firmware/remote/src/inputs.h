// Joystick (through the 4051 mux) and the three buttons.
#pragma once
#include <stdint.h>

namespace inputs {

struct Raw {        // what the hardware gives
  int x, y;         // ADC 0..1023 of CH_X, CH_Y
  bool btn1, btn2, sw;  // pressed = true
};

struct Stick {      // what the robot gets (see CommandPacket)
  int16_t x, y;     // 0..1023, 512 = centre; x higher = right, y higher = forward
};

void begin();                    // pins, then measures the stick centre (stick untouched)
int readMux(uint8_t channel);    // one mux channel (also used for the battery)
Raw read();
Stick toStick(const Raw& r);     // centre + STICK_ROTATED applied
int centreX();
int centreY();

}  // namespace inputs
