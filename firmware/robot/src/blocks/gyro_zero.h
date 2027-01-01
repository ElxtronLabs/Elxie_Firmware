// The gyro's zero: what it reads while ELXIE stands still. Measured only when it really does (switched on in a hand it
// would be wrong for the whole session, and every turn with it), and again whenever it stands still with the wheels off.
// No hardware access: tested on the PC (test_host/road/test_gyro_zero.cpp).
#pragma once
#include <math.h>
#include <stdint.h>

#include "blocks_config.h"

class GyroZero {
 public:
  // Every reading, raw deg/s on the three axes. True when there is a new zero.
  bool update(const float dps[3], uint32_t dtMs, bool driving) {
    if (driving) {
      reset();
      return false;
    }
    bool still = true;
    for (int k = 0; k < 3; ++k) {
      if (n_ == 0) { lo_[k] = hi_[k] = dps[k]; sum_[k] = 0; }
      lo_[k] = fminf(lo_[k], dps[k]);
      hi_[k] = fmaxf(hi_[k], dps[k]);
      sum_[k] += dps[k];
      still &= hi_[k] - lo_[k] <= GYRO_STILL_DPS && fabsf(dps[k]) <= GYRO_ZERO_MAX_DPS;
    }
    ++n_;
    ms_ += dtMs;
    if (!still) {
      reset();
      return false;
    }
    if (ms_ < GYRO_STILL_MS) return false;
    for (int k = 0; k < 3; ++k) zero_[k] = sum_[k] / n_;
    reset();
    ready_ = true;
    return true;
  }
  void reset() { ms_ = n_ = 0; }  // also after a break in the readings
  bool ready() const { return ready_; }
  float zero(int axis) const { return zero_[axis]; }

 private:
  float lo_[3] = {}, hi_[3] = {}, sum_[3] = {}, zero_[3] = {};
  uint32_t ms_ = 0, n_ = 0;
  bool ready_ = false;
};
