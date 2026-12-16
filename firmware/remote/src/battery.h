// Remote battery (one 18650 cell through a divider on mux channel 4).
#pragma once
#include <stdint.h>
namespace battery {
uint16_t readMv();          // averaged and smoothed cell millivolts
uint8_t percent(uint16_t mv);
uint16_t lastRaw();         // last averaged ADC reading (to check the divider maths)
}  // namespace battery
