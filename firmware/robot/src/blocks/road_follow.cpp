#include "road_follow.h"

#include <math.h>

#include "blocks_config.h"

namespace road {

const char* choiceName(Choice c) {
  switch (c) {
    case Choice::NONE: return "none";
    case Choice::STRAIGHT: return "road goes on: straight";
    case Choice::LEFT: return "corner: left";
    case Choice::RIGHT: return "corner: right";
    case Choice::T_LEFT: return "T: left";
    case Choice::T_RIGHT: return "T: right";
  }
  return "?";
}

static uint8_t count(uint8_t v) {
  uint8_t n = 0;
  for (; v; v &= (uint8_t)(v - 1)) ++n;
  return n;
}
static float clampPct(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

View look(const uint8_t line[8]) {
  View v;
  float sum = 0, weighted = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    if (line[i] >= LINE_THRESHOLD) v.black |= (uint8_t)(1u << i);
    if (line[i] > ROAD_LINE_FLOOR) v.seen = true;
    if (line[i] <= ROAD_CIRCLE_FLOOR) continue;
    const float w = line[i] - ROAD_CIRCLE_FLOOR;
    sum += w;
    weighted += w * (-100.0f + i * (200.0f / 7.0f));
  }
  if (v.seen) v.position = weighted / sum;
  return v;
}

void Follower::start(float speedPct, float mmPerS, Mode mode) {
  const float learned = learned_;
  *this = Follower();
  learned_ = learned;
  mode_ = mode;
  speed_ = speedPct;
  mmPerS_ = guess_ = mmPerS;
}

void Follower::beginTurn(const Input& in) {
  yaw0_ = in.yaw;
  second_ = false;
  backs_ = 0;
  sideYaw_ = in.yaw;
  turner_.begin(in.yaw);
  enter(Phase::TURN);
}

// Turn on the spot (dir +1 = left), see road_turn.h.
Output Follower::spin(const Input& in, int8_t dir) {
  if (!in.yawOk) return {-ROAD_TURN_BLIND_PCT * dir, ROAD_TURN_BLIND_PCT * dir};
  return turner_.update(in.yaw, dir, in.dtMs, ROAD_CORNER_DPS);
}

// The wheel on the outside of the bend faster, the inside one slower, by how far the tape is off the middle.
Output Follower::centre(const Input& in) {
  if (in.seen) {
    lastPos_ = in.position;
    searching_ = false;
  } else if (branchSide_ != 0 && !(turnSide_ && fabsf(lastPos_) >= ROAD_CIRCLE_SIDE) && mm_ < 2 * ROAD_AXLE_MM) {
    lastPos_ = branchSide_;  // it seemed to go on past a branch but ended: a hairpin, the branch was the road
  }
  if (!in.seen && fabsf(lastPos_) >= ROAD_CIRCLE_SIDE) {  // a sharp bend: the tape slipped off this end
    if (!searching_) {
      searching_ = true;
      turner_.begin(in.yaw);
    }
    trackMm_ = 0;  // coming back onto the tape at a slant is no branch
    return spin(in, lastPos_ < 0 ? 1 : -1);
  }
  // Gentle for a tape a little off the middle, full strength at the end of the bar. The gyro damps the swing: only
  // turning faster or slower than the road itself does counts.
  const float e = lastPos_ / 100.0f;
  float corr = ROAD_CIRCLE_STEER * cruise_ * e * (ROAD_STEER_SOFT + (1 - ROAD_STEER_SOFT) * fabsf(e));
  if (in.yawOk && in.dtMs > 0) {
    if (!yawsSet_) for (float& y : yaws_) y = in.yaw;
    yawsSet_ = true;
    for (int i = 5; i > 0; --i) yaws_[i] = yaws_[i - 1];
    yaws_[0] = in.yaw;
    const float dt = in.dtMs / 1000.0f, dps = (yaws_[0] - yaws_[5]) / (5 * dt);
    bend_ += (dps - bend_) * dt / ROAD_STEER_BEND_S;
    const bool straightOn = in.seen && fabsf(lastPos_) <= ROAD_CRUISE_POS && fabsf(bend_) <= ROAD_CRUISE_DPS && fabsf(dps) <= 2 * ROAD_CRUISE_DPS;
    straightMs_ = straightOn ? straightMs_ + in.dtMs : 0;
    cruise_ += straightMs_ >= ROAD_CRUISE_MS ? (ROAD_CRUISE - 1) * dt / ROAD_CRUISE_UP_S : (straightOn ? 0 : -(ROAD_CRUISE - 1) * dt / ROAD_CRUISE_DOWN_S);
    cruise_ = clampPct(cruise_, 1, ROAD_CRUISE);
    corr += clampPct((dps - bend_) * ROAD_STEER_DAMP, -ROAD_STEER_DAMP_MAX, ROAD_STEER_DAMP_MAX);  // + = turning left: steer right
  }
  const float v = speed_ * cruise_;
  return {clampPct(v + corr, 0, MOTOR_MAX_SPEED), clampPct(v - corr, 0, MOTOR_MAX_SPEED)};
}

Output Follower::update(const Input& in) {
  const uint8_t n = count(in.black);
  const bool wide = n >= ROAD_BRANCH_SENSORS;
  const bool l = wide && (in.black & 0x01), r = wide && (in.black & 0x80);
  const float effMs = speed_ > 0 ? (in.outLeft + in.outRight) * 0.5f / speed_ * in.dtMs : 0;
  const float moved = mmPerS_ * effMs / 1000.0f;
  phaseMs_ += in.dtMs;
  mm_ += moved;
  trackMm_ += moved;
  odo_ += moved;
  for (uint8_t i = 0; i < 8; ++i)
    if ((in.black & ~was_) & (1u << i)) on_[i] = odo_;
  was_ = in.black;
  if (phase_ > Phase::LOOK) cruise_ = 1;  // slowly into a corner: it stops in the right place
  const Output straight{speed_ * cruise_, speed_ * cruise_};

  if (mode_ == Mode::CIRCLE) return centre(in);

  switch (phase_) {
    case Phase::TRACK: {
      if ((l || r) && trackMm_ >= ROAD_AFTER_TURN_MM) {
        left_ = l;
        right_ = r;
        mm_ = 0;
        clear_ = 0;
        bandEffMs_ = 0;
        bandMax_ = n;
        enter(Phase::BRANCH);
        searching_ = false;
        return straight;
      }
      return centre(in);
    }

    case Phase::BRANCH:  // over the branch: no steering, its black would pull ELXIE to one side
      left_ |= l;
      right_ |= r;
      clear_ = wide ? 0 : (uint8_t)(clear_ + 1);
      if (clear_ < 2) bandEffMs_ += effMs;  // up to the first clear reading
      if (n > bandMax_) bandMax_ = n;
      if (clear_ >= 2 && mm_ < ROAD_BRANCH_MIN_MM + 2 * moved) {  // a flicker
        enter(Phase::TRACK);
      } else if (clear_ >= 2) {
        if (bandMax_ >= ROAD_TAPE_SENSORS && bandEffMs_ > 0) {  // a tape crossed squarely: speed and place are known
          const float v = clampPct(ROAD_TAPE_MM * 1000.0f / bandEffMs_, guess_ * 0.4f, guess_ * 1.8f);
          mmPerS_ += (v - mmPerS_) * ROAD_TAPE_TRUST;
          mm_ = ROAD_TAPE_MM + mmPerS_ * effMs / 1000.0f;
        }
        lookMm_ = 0;
        ahead_ = 0;
        enter(Phase::LOOK);
      } else if (mm_ > ROAD_BRANCH_MAX_MM) {  // a pad or a wide patch, not a road
        enter(Phase::TRACK);
      }
      return straight;

    case Phase::LOOK: {  // past it: does the road go on?
      lookMm_ += moved;
      if (wide) {  // the far part of a slanted branch
        left_ |= l;
        right_ |= r;
        clear_ = 0;
        enter(Phase::BRANCH);
        return straight;
      }
      ahead_ = (in.black & 0x7E) ? (uint8_t)(ahead_ < 255 ? ahead_ + 1 : 255) : 0;  // not the two ends
      if (lookMm_ < ROAD_LOOK_MM) return straight;
      if (ahead_ >= 2) {
        decide(Choice::STRAIGHT);
        turnSide_ = false;
        branchSide_ = left_ == right_ ? 0 : (left_ ? -100 : 100);
        enter(Phase::TRACK);
        return straight;
      }
      const bool t = left_ && right_;
      sign_ = t ? (ROAD_T_LEFT ? 1 : -1) : (left_ ? 1 : -1);
      decide(t ? (sign_ > 0 ? Choice::T_LEFT : Choice::T_RIGHT) : (sign_ > 0 ? Choice::LEFT : Choice::RIGHT));
      const uint8_t end = sign_ > 0 ? 0 : 7, next = sign_ > 0 ? 1 : 6, third = sign_ > 0 ? 2 : 5;
      square_ = t || fabsf(on_[end] - on_[next]) <= ROAD_SQUARE_MM || fabsf(on_[end] - on_[third]) <= 2 * ROAD_SQUARE_MM;
      left_ = t;  // both kept: the other way is worth a try
      right_ = t;
      rollTo_ = ROAD_AXLE_MM + learned_;
      rolls_ = 0;
      enter(Phase::ROLL);
      return straight;
    }

    case Phase::ROLL:  // the wheels over the corner
      if (mm_ < rollTo_ && phaseMs_ < ROAD_ROLL_MAX_MS) return straight;
      enter(Phase::PAUSE);
      return {};

    case Phase::PAUSE:
      if (phaseMs_ >= ROAD_PAUSE_MS) {
        if (rolls_ == 0) {
          beginTurn(in);
        } else {  // go on with the turn
          sideYaw_ = in.yaw;
          turner_.begin(in.yaw);
          enter(Phase::TURN);
        }
      }
      return {};

    case Phase::TURN: {
      const float turned = in.yawOk ? (in.yaw - yaw0_) * sign_ : 0;  // from the first heading, this way
      turned_ = turned;
      const bool mid = in.black & 0x18;  // the two middle sensors
      const bool found = in.yawOk ? (turned >= (square_ ? ROAD_SQUARE_MIN_DEG : ROAD_TURN_MIN_DEG) && mid) || (turned >= ROAD_TURN_ANY_DEG && in.black)
                                  : phaseMs_ >= ROAD_TURN_BLIND_MS * (second_ ? 3u : 1u) && mid;
      if (found) {
        enter(Phase::SETTLE);
        return {};
      }
      // A square corner, and its road is under the middle too soon: ELXIE turned before it got there. The road is
      // right under the bar, so roll on by the bar's distance to the wheels, then finish the turn on the road.
      if (square_ && in.yawOk && mid && turned >= ROAD_TURN_MIN_DEG && rolls_ < 2 && !second_) {
        ++rolls_;
        mm_ = 0;
        rollTo_ = GRID_SENSOR_OFFSET_MM;
        enter(Phase::ROLL);
        return {};
      }
      if (turned >= ROAD_TURN_MAX_DEG || phaseMs_ >= ROAD_TURN_MAX_MS * (second_ ? 2u : 1u)) {
        if (left_ && right_ && !second_) {  // a T: the other way
          second_ = true;
          sign_ = (int8_t)-sign_;
          phaseMs_ = 0;
          sideYaw_ = in.yaw;
          turner_.begin(in.yaw);
          decide(sign_ > 0 ? Choice::T_LEFT : Choice::T_RIGHT);
          return {};
        }
        enter(Phase::LOST);
        return {};
      }
      if (in.yawOk && phaseMs_ >= ROAD_TURN_STUCK_MS && (in.yaw - sideYaw_) * sign_ < ROAD_TURN_STUCK_DEG) {
        stuck_ = true;
        enter(Phase::LOST);
        return {};
      }
      return spin(in, sign_);
    }

    case Phase::SETTLE:
      if (phaseMs_ < ROAD_PAUSE_MS) return {};
      if (in.yawOk) turned_ = (in.yaw - yaw0_) * sign_;
      trackMm_ = 0;
      if (square_ && in.black && rolls_ == 0 && backs_ == 0 && fabsf(turned_ - 90) < 15) {  // + = came out past the road
        const float past = -sign_ * in.position * ROAD_BAR_HALF_MM / 100.0f;
        learned_ = clampPct(learned_ - ROAD_LEARN * past, -ROAD_LEARN_MAX_MM, ROAD_LEARN_MAX_MM);
      }
      if (in.black || backs_ >= 2) {  // not back and forth for ever: following looks for the road too
        turnSide_ = true;
        branchSide_ = sign_ > 0 ? -100 : 100;  // stopped too soon and the road slips away: go on turning that way
        mm_ = 0;
        enter(Phase::TRACK);
      } else {  // turned on past it while stopping
        sideYaw_ = in.yaw;
        turner_.begin(in.yaw);
        ++backs_;
        enter(Phase::BACK);
      }
      return {};

    case Phase::BACK:
      if (in.black & 0x3C) {
        enter(Phase::SETTLE);
        return {};
      }
      if (phaseMs_ >= ROAD_BACK_MAX_MS || (in.yawOk && (sideYaw_ - in.yaw) * sign_ >= ROAD_BACK_DEG)) {
        enter(Phase::LOST);
        return {};
      }
      return spin(in, (int8_t)-sign_);

    case Phase::LOST:
      return {};
  }
  return {};
}

}  // namespace road
