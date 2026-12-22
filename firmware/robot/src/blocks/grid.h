// Grid mat calibration and test commands over USB serial (115200), for CALIBRATE_GRID.bat
// and the serial monitor. Only these commands drive grid steps for now; Card Coding's
// Forward card is unchanged. See docs/firmware/GRID_CALIBRATION.md.
//
//   gridcal line start | done   line sensors on the mat (slide ELXIE by hand, no motors)
//   gridcal speed [pct]         drive from the START pad up to square 2 at pct % (default 20), measure mm/s, save
//   gridtrim <mm> | reset       ELXIE stopped <mm> past the square centre (negative: short)
//   gridstep                    one square forward
//   gridturn left | right       quarter turn on the spot
//   gridplace <1-16> <up|right|down|left>, gridreset (= 14 up), grid?, gridstop
#pragma once
#include <stdint.h>

namespace gridcmd {
void begin();                       // loads /gridcal.bin
uint8_t kind(const char* line);     // 0 = not a grid command, 1 = needs Blocks mode, 2 = info only
void run(const char* line);         // Blocks mode must be on for kind 1
void tick();                        // every Blocks control tick: reports finished steps / turns
bool busy();                        // a grid step, turn or line calibration is running
// Saved grid calibration for other users of grid steps (Card Magic). false: speed not calibrated.
bool stepParams(float* mmPerS, float* trimMm, uint8_t* speedPct);
}  // namespace gridcmd
