// The surface check of Adventure 4: before a run ELXIE turns a little left and right over the road, and each
// line sensor learns this table and this tape. No calibration by hand on a new surface. Pure logic, no
// hardware (test_host/road/test_surface.cpp); Motion turns the wheels, road_runner uses the result.
// The result is for this mission only: the robot's saved calibration is the starting point and never changes.
#pragma once
#include <stdint.h>

#include "road_follow.h"

namespace road {

enum class SurfaceResult : uint8_t {
  OK,
  NO_ROAD,    // no sensor saw a clear step from light to dark: no tape, or a table as dark as the tape
  UNCLEAR,    // the table itself is too patterned
  NO_TURN,    // the wheels did not turn ELXIE
};

struct Surface {
  uint16_t white[8], black[8];  // raw reading of the table / the tape, per line sensor (left to right)
  uint8_t sawTape;              // bit i = sensor i passed over the tape
};

class SurfaceCheck {
 public:
  void start(float yaw);
  Output update(float yaw, const uint16_t raw[8], uint32_t dtMs);
  bool done() const { return leg_ >= 3; }
  float legDeg(uint8_t leg) const { return legEnd_[leg]; }  // heading after each turn, from the start, + = left
  float tapeDeg() const { return target_; }                  // where the tape is under the middle sensors: the end
  // Once, when done. savedWhite / savedBlack: the robot's own calibration, it knows how the sensors differ.
  SurfaceResult result(const uint16_t savedWhite[8], const uint16_t savedBlack[8], Surface* out);

 private:
  static const uint16_t MAX_SAMPLES = 300;
  float tapeYaw() const;
  uint16_t raw_[8][MAX_SAMPLES];
  float yawAt_[MAX_SAMPLES];
  float legEnd_[3] = {}, target_ = 0;
  float cutYaw_ = 0, coast_ = ROAD_SURFACE_COAST_DEG;  // wheels off here; how far it rolled on
  uint16_t n_ = 0, from_ = 0, to_ = 0;  // samples; from_..to_ = the long turn from left to right
  uint8_t leg_ = 3;  // 0 left, 1 right, 2 back to the start, 3 done
  bool noTurn_ = false;
  float yaw0_ = 0, checkYaw_ = 0, boost_ = 0;
  uint32_t legMs_ = 0, pauseMs_ = 0, checkMs_ = 0;
};

}  // namespace road
