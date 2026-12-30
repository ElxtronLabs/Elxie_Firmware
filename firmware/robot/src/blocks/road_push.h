// More power when ELXIE is stuck on a road (Adventure 4): the grid mat holds the wheels more than a table does.
// No wheel sensors, so it goes by the line sensors: while ELXIE drives, the table and the tape pass under them
// and their raw readings change; on the spot they hardly do. Recordings of 29 Dec 2026, changes within 0.8 s, noise averaged out:
// driving on a table 154 or more (its bare wood alone 64), stuck on the mat at 10 % 54 or less.
// Pure logic, no hardware (test_host/road/test_push.cpp).
#pragma once
#include <stdint.h>

#include "blocks_config.h"

namespace road {

class Push {
 public:
  void start() { *this = Push(); }
  // Every control tick. driving: the wheels should move ELXIE along the road (not a pause or a turn).
  void update(const uint16_t raw[8], bool driving, uint32_t dtMs) {
    if (!driving) {
      clear();
      resting_ = true;
      return;
    }
    if (resting_) {  // off again after a corner: what it took to start before
      resting_ = false;
      extra_ = start_;
      waitMs_ = ROAD_PUSH_EASE_MS;
    }
    for (uint8_t i = 0; i < 8; ++i) sum_[i] += raw[i];
    ++n_;
    blockMs_ += dtMs;
    waitMs_ = waitMs_ > dtMs ? waitMs_ - dtMs : 0;
    if (blockMs_ < BLOCK_MS) return;
    for (uint8_t i = 0; i < 8; ++i) {  // the mean of 50 ms, so noise does not count as movement
      mean_[blocks_ % BLOCKS][i] = (uint16_t)(sum_[i] / n_);
      sum_[i] = 0;
    }
    ++blocks_;
    n_ = 0;
    blockMs_ = 0;
    if (waitMs_ > 0) return;
    const uint32_t have = blocks_ < BLOCKS ? blocks_ : BLOCKS;
    bool moves = false;
    for (uint8_t i = 0; i < 8 && !moves; ++i) {
      uint16_t lo = 65535, hi = 0;
      for (uint8_t k = 0; k < have; ++k) {
        if (mean_[k][i] < lo) lo = mean_[k][i];
        if (mean_[k][i] > hi) hi = mean_[k][i];
      }
      moves = hi - lo >= ROAD_PUSH_RAW;
    }
    if (moves) {  // rolling takes less than starting: ease off, or ELXIE gets too fast for the next bend
      if (stuck_) start_ = extra_;
      stuck_ = false;
      if (extra_ > floor_) {
        extra_ = extra_ - ROAD_PUSH_STEP > floor_ ? extra_ - ROAD_PUSH_STEP : floor_;
        waitMs_ = ROAD_PUSH_EASE_MS;
      }
      return;
    }
    if (blocks_ < BLOCKS) return;
    if (!stuck_ && extra_ < start_) floor_ = extra_ + ROAD_PUSH_STEP;  // eased off too far: not below this again
    stuck_ = true;
    extra_ = extra_ + ROAD_PUSH_STEP > ROAD_PUSH_LAST_MAX ? ROAD_PUSH_LAST_MAX : extra_ + ROAD_PUSH_STEP;
    waitMs_ = extra_ >= ROAD_PUSH_MAX ? ROAD_PUSH_LAST_WAIT_MS : ROAD_PUSH_WAIT_MS;
  }
  float extra() const { return extra_; }  // % added to a driving wheel
  // A wheel's power with the extra; a slow inside wheel gets less of it, a stopped one none.
  float add(float pct) const { return pct <= 0 ? pct : pct + extra_ * (pct < FULL ? pct / FULL : 1); }
  // The reverse: what the wheel would get without it (the follower reckons distance with that).
  float without(float pct) const { return pct <= 0 ? pct : pct >= FULL + extra_ ? pct - extra_ : pct * FULL / (FULL + extra_); }

 private:
  void clear() {
    blocks_ = n_ = blockMs_ = waitMs_ = 0;
    for (uint32_t& s : sum_) s = 0;
  }
  static constexpr uint32_t BLOCK_MS = 50;
  static constexpr uint32_t BLOCKS = 16;  // 0.8 s
  static constexpr float FULL = 10;       // % from which a wheel gets all of the extra
  uint16_t mean_[BLOCKS][8] = {};
  uint32_t sum_[8] = {};
  uint32_t blocks_ = 0, n_ = 0, blockMs_ = 0, waitMs_ = 0;
  float extra_ = 0, start_ = 0, floor_ = 0;  // now; what got it moving; what keeps it moving
  bool stuck_ = false, resting_ = false;
};

}  // namespace road
