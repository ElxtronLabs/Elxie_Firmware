// Turning on the spot for Adventure 4: the surface check, corners, and looking for a lost road.
// Both wheels against each other, with more or less power to turn at about ROAD_TURN_DPS. The grid mat can hold it even at
// full power: both motors stall and the battery sags (7.7 to 5.5 V, robot test 30 Dec 2026). Then it "walks": one
// wheel at a time, in turns. The same turning force as both wheels, half the current, and every change is a jolt.
// Left and right wheel take turns, so ELXIE stays about where it is. Pure logic, no hardware.
#pragma once
#include <stdint.h>

#include "blocks_config.h"

namespace road {

struct Output {
  float left = 0, right = 0;  // %
};

class Turner {
 public:
  void begin(float yaw) {  // a new turn; how ELXIE has to turn on this surface is kept
    for (float& y : yaws_) y = yaw;
    power_ = ROAD_TURN_MIN_PCT;
    moving_ = false;
    heldMs_ = stepMs_ = 0;
  }
  // dir +1 = left. Every control tick.
  Output update(float yaw, int dir, uint32_t dtMs, float target = ROAD_TURN_DPS) {
    if (dtMs == 0) dtMs = 1;
    for (uint8_t i = SPAN; i > 0; --i) yaws_[i] = yaws_[i - 1];
    yaws_[0] = yaw;
    const float dt = dtMs / 1000.0f, dps = (yaws_[0] - yaws_[SPAN]) * dir / (SPAN * dt);
    stepMs_ += dtMs;
    if (!moving_ && dps > 15) {  // off: moving takes far less than starting
      moving_ = true;
      started_ = power_;
      const float ease = (power_ < ROAD_TURN_MIN_PCT ? power_ : ROAD_TURN_MIN_PCT) * 0.6f;
      power_ = ease + (started_ - ease) * hold_;
    } else if (!moving_) {
      power_ += ROAD_TURN_RISE * dt;
    } else {
      power_ += (target - dps) * ROAD_TURN_KI * dt;
      if (dps < 3) {  // eased off too far: this robot or surface needs more of it to keep turning
        moving_ = false;
        power_ = started_;
        hold_ = hold_ > 0.6f ? 1.0f : hold_ + 0.35f;
      }
    }
    power_ = limit(power_);
    heldMs_ = !moving_ && power_ >= ROAD_TURN_BOOST_PCT ? heldMs_ + dtMs : 0;
    if (!walking_ && heldMs_ >= ROAD_TURN_HELD_MS) {
      walking_ = true;
      stepMs_ = 0;
    }
    float pct = moving_ ? limit(power_ + ROAD_TURN_KP * (target - dps)) : power_;
    if (!walking_) return {-pct * dir, pct * dir};
    if (pct < ROAD_WALK_MIN_PCT) pct = ROAD_WALK_MIN_PCT;
    const bool right = (stepMs_ / ROAD_WALK_STEP_MS) % 2 == 0;
    return right ? Output{0, pct * dir} : Output{-pct * dir, 0};
  }
  bool walking() const { return walking_; }
  void setWalking(bool w) { walking_ = w; }

 private:
  static float limit(float p) { return p < ROAD_TURN_LEAST_PCT ? ROAD_TURN_LEAST_PCT : (p > ROAD_TURN_BOOST_PCT ? ROAD_TURN_BOOST_PCT : p); }
  static constexpr uint8_t SPAN = 5;  // ticks the turning speed is measured over
  float yaws_[SPAN + 1] = {};
  float power_ = 0, started_ = 0;
  float hold_ = 0;  // how much of the starting power stays once ELXIE turns, 0..1 (learned)
  uint32_t stepMs_ = 0, heldMs_ = 0;
  bool moving_ = false, walking_ = false;
};

}  // namespace road
