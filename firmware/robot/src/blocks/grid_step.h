// Grid mat step (Adventure 2 "Forward = one square"): pure logic, no hardware, so it is
// tested on the PC (test_host/grid). Motion feeds it, every control tick, how many of the
// 8 line sensors see black and how fast the wheels are being driven (fraction of the step speed),
// and drives at the speed it returns.
//
// No wheel encoders: distance = calibrated speed (mm/s at the step speed) x time. The step
// re-syncs on the next line's leading edge, so errors don't add up from square to square.
//
// Mat: GRID_SQUARE_MM white squares, GRID_LINE_MM black lines, GRID_PITCH_MM centre to
// centre. ELXIE starts centred in a square (wheel axle on the centre); its line sensor bar is
// GRID_SENSOR_OFFSET_MM ahead of the axle. After the leading edge it drives on
//   afterLeadMm() + trim = GRID_PITCH_MM - (GRID_SQUARE_MM / 2 - GRID_SENSOR_OFFSET_MM) + trim
//
// Speed calibration run (gridcal speed): from the START pad below square 14 facing up, drive
// up the column. The first GRID_CAL_RUNUP_LINES lines (bottom border) are run-up only; the
// next GRID_CAL_LINES leading edges are exactly GRID_PITCH_MM apart, which gives mm/s.
// It then finishes centred in the last square (square 2).
#pragma once
#include <stdint.h>

#include "blocks_config.h"

namespace grid {

enum Result : uint8_t { RUNNING, OK, NO_LINE, LINE_TOO_WIDE, TIMEOUT, NOT_CALIBRATED, BAD_SPEED, UNEVEN };
const char* resultName(Result r);

struct Input {
  uint8_t lineCount;  // line sensors seeing black (0..8)
  float speedFrac;    // wheels' actual drive / step speed (0 while starting, ~1 at speed)
  uint32_t dtMs;
};

// One line crossed (diagnostics, printed by gridcal speed / gridstep).
struct LineEvent {
  uint32_t ms;      // time since the start of the run at its leading edge
  uint8_t sensors;  // line sensors on black when it was confirmed
};
constexpr uint8_t kMaxLineEvents = GRID_CAL_RUNUP_LINES + GRID_CAL_LINES;

struct Output {
  float speed;  // % forward; 0 when finished
  Result result;
};

// Distance from a line's leading edge (seen by the sensor bar) to the next square's centre.
constexpr float afterLeadMm() { return GRID_PITCH_MM - (GRID_SQUARE_MM / 2.0f - GRID_SENSOR_OFFSET_MM); }

class Step {
 public:
  // speedPct: drive speed (%). mmPerS: calibrated speed at speedPct. calibrate = measure it instead.
  void start(float mmPerS, float trimMm, bool calibrate, uint8_t speedPct);
  uint8_t speedPct() const { return speedPct_; }
  Output update(const Input& in);
  bool running() const { return phase_ != DONE; }
  bool calibrating() const { return calibrate_; }
  Result result() const { return result_; }
  float mmPerS() const { return mmPerS_; }            // measured, after a speed run
  float gapSpreadPct() const { return spreadPct_; }   // speed run: how much the gaps differed
  float lineWidthMm() const { return lineWidthMm_; }  // last line crossed, 0 if not known
  uint8_t linesCrossed() const { return linesSeen_; }
  const LineEvent& lineEvent(uint8_t i) const { return events_[i < kMaxLineEvents ? i : 0]; }
  uint8_t lineEvents() const { return linesSeen_ < kMaxLineEvents ? linesSeen_ : kMaxLineEvents; }
  float gapMmPerS(uint8_t gap) const;  // speed run: speed over timed gap 0 / 1 (0 if not known)

 private:
  enum Phase : uint8_t { SEEK, FINISH, DONE };
  Output finish(Result r);
  float mm(float effMs) const { return mmPerS_ * effMs / 1000.0f; }
  Phase phase_ = DONE;
  Result result_ = OK;
  bool calibrate_ = false;
  uint8_t speedPct_ = GRID_SPEED_DEFAULT;
  bool armed_ = false;    // off any line since the last one (step: true at start, a line under the bar counts)
  bool widthDone_ = false;
  uint8_t linesSeen_ = 0;
  uint8_t offCount_ = 0;
  uint8_t onCount_ = 0;     // a line counts after 2 readings in a row (one noisy reading doesn't)
  float onFirstEff_ = 0;    // effMs_ at the first of those readings = the leading edge
  uint32_t onFirstMs_ = 0;
  LineEvent events_[kMaxLineEvents] = {};
  uint32_t elapsedMs_ = 0;
  float effMs_ = 0;       // time driven, weighted by speedFrac ("time at full grid speed")
  float leadEff_[GRID_CAL_LINES] = {};
  float lastLeadEff_ = 0;
  float mmPerS_ = 0, trimMm_ = 0, lineWidthMm_ = 0, spreadPct_ = 0;
};

// Where ELXIE is on the 4 x 4 mat. Squares 1..16, row by row from the top-left;
// heading 0 = up the mat, 1 = right, 2 = down, 3 = left.
struct Nav {
  uint8_t square = GRID_START_SQUARE;
  uint8_t heading = 0;
  uint8_t ahead() const;  // square one Forward would reach, 0 = off the mat
  void turn(bool left) { heading = (uint8_t)((heading + (left ? 3 : 1)) % 4); }
  bool forward();         // false (and no change) if it would leave the mat
  void reset() { square = GRID_START_SQUARE; heading = 0; }
};
const char* headingName(uint8_t h);

}  // namespace grid
