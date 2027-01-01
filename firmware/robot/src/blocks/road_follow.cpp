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
    if (line[i] >= ROAD_CLEAR_BLACK) v.clear |= (uint8_t)(1u << i);
    if (line[i] > ROAD_LINE_FLOOR) v.seen = true;
    if (line[i] <= ROAD_CIRCLE_FLOOR) continue;
    const float w = line[i] - ROAD_CIRCLE_FLOOR;
    sum += w;
    weighted += w * (-100.0f + i * (200.0f / 7.0f));
  }
  if (v.seen) v.position = weighted / sum;
  return v;
}

Curve curveOf(float radiusMm) {
  return radiusMm < ROAD_CURVE_TIGHT_MM ? Curve::TIGHT : radiusMm < ROAD_CURVE_EASY_MM ? Curve::MEDIUM : Curve::EASY;
}
const char* curveName(Curve c) { return c == Curve::TIGHT ? "Tight curve" : c == Curve::MEDIUM ? "Medium curve" : "Easy curve"; }
bool curveHolds(Curve c, uint8_t speed) { return speed <= (uint8_t)c + 1; }
uint8_t curveSpeedPct(Curve c, uint8_t speed) {
  if (speed <= 1) return ROAD_SPEED_SLOW;
  if (speed == 2) return ROAD_SPEED_MEDIUM;
  return curveHolds(c, speed) ? ROAD_SPEED_FAST_OK : ROAD_SPEED_FAST;
}

void CurveCounter::start(float yaw, float minDeg) {
  *this = CurveCounter();
  min_ = minDeg;
  from_ = far_ = yaw;
}

void CurveCounter::close(float at) {
  if (fabsf(at - from_) >= min_ && count_ < 255) ++count_;
  from_ = far_ = at;
  dir_ = 0;
}

void CurveCounter::update(float yaw, uint32_t dtMs) {
  if (dir_ == 0) {
    far_ = yaw;
    if (fabsf(yaw - from_) >= ROAD_CURVE_BACK_DEG) dir_ = yaw > from_ ? 1 : -1;
  } else if ((yaw - far_) * dir_ > 0) {
    far_ = yaw;
  } else if ((far_ - yaw) * dir_ >= ROAD_CURVE_BACK_DEG) {  // the other way now: that turn began at the farthest point
    const int8_t other = (int8_t)-dir_;
    close(far_);
    dir_ = other;
    far_ = yaw;
  }
  ms_ += dtMs;
  if (ms_ < ROAD_STRAIGHT_MS / 3) return;
  ms_ = 0;
  // The average over the time, not the gyro: small steering movements on a straight cancel out.
  if (pastN_ == 3 && fabsf(yaw - past_[2]) < ROAD_STRAIGHT_DPS * ROAD_STRAIGHT_MS / 1000.0f) close(yaw);
  past_[2] = past_[1];
  past_[1] = past_[0];
  past_[0] = yaw;
  if (pastN_ < 3) ++pastN_;
}

// The middle of the dark sensors, only those up to 2.5 sensors from it: the whole road tape, not a strip beside it.
float tapeNear(const uint8_t line[8], float last) {
  float at = (last + 100) * 7 / 200;
  int8_t start = -1;
  for (int8_t i = 0; i < 8; ++i)  // the sensor on the road nearest to where the tape was
    if (line[i] > ROAD_LINE_FLOOR && (start < 0 || fabsf(i - at) < fabsf(start - at))) start = i;
  if (start < 0) return last;
  if (fabsf(start - at) > 1) at = start;
  for (uint8_t k = 0; k < 3; ++k) {
    float sum = 0, weighted = 0;
    for (uint8_t i = 0; i < 8; ++i) {
      if (fabsf(i - at) > 2.5f || line[i] <= ROAD_CIRCLE_FLOOR) continue;
      sum += line[i] - ROAD_CIRCLE_FLOOR;
      weighted += i * (float)(line[i] - ROAD_CIRCLE_FLOOR);
    }
    if (sum <= 0) break;
    at = weighted / sum;
  }
  return at * 200 / 7 - 100;
}

bool strip(uint8_t black) {
  if (count(black) >= ROAD_BRANCH_SENSORS) return true;
  const uint8_t starts = black & (uint8_t)~(black << 1);  // the left end of every group of black sensors
  return count(starts) >= 2;
}

uint8_t LineCounter::sensors() const { return count(seen_); }

// A strip w wide, crossed at the slant a at speed v: every sensor is on it for w / (v cos a), and it reaches the next
// sensor p tan a / v later. Both together give v without knowing a. Only the outer sensors: the road is under the others.
void LineCounter::measure() {
  mmPerS_ = slant_ = 0;
  float dwell = 0, least = 1e9f, l = 0, r = 0, lAt = 0, rAt = 0;
  uint8_t nl = 0, nr = 0;
  static const uint8_t kOuter[4] = {0, 1, 6, 7};
  for (uint8_t i : kOuter) {
    if (!(seen_ & (1u << i)) || on_[i] < from_ || off_[i] <= on_[i]) continue;
    dwell = fmaxf(dwell, off_[i] - on_[i]);  // the longest: one at the strip's end only clips it
    least = fminf(least, off_[i] - on_[i]);
    const float mid = (on_[i] + off_[i]) / 2.0f;
    if (i < 4) { l += mid; lAt += i; ++nl; }
    else { r += mid; rAt += i; ++nr; }
  }
  if (!nl || !nr || dwell > 1.6f * least) return;  // they do not agree: the road was under one of them too
  const float stay = dwell / ROAD_TAPE_MM;  // ms per mm
  const float skew = (r / nr - l / nl) / (rAt / nr - lAt / nl) / ROAD_SENSOR_MM;
  const float sin = skew / stay;
  if (fabsf(sin) > 0.5f) return;  // past 30 degrees the sensor spacing decides too much
  mmPerS_ = 1000.0f / (stay * sqrtf(1 - sin * sin));
  slant_ = asinf(sin) * 57.2958f;
}

bool LineCounter::close() {
  open_ = false;
  if (ticks_ < ROAD_LINE_TICKS || sensors() < ROAD_LINE_SENSORS || full_ > ROAD_LINE_MS || last_ - from_ > ROAD_LINE_MAX_MS) return false;
  measure();
  return true;
}

bool LineCounter::update(uint8_t black, uint32_t dtMs) {
  t_ += dtMs;
  for (uint8_t i = 0; i < 8; ++i) {
    const uint8_t bit = (uint8_t)(1u << i);
    if (black & ~was_ & bit) on_[i] = t_;
    if (was_ & ~black & bit) off_[i] = t_;
  }
  was_ = black;
  if (strip(black)) {
    if (!open_) {
      open_ = true;
      from_ = t_;
      full_ = 0;
      seen_ = ticks_ = 0;
    }
    last_ = t_;
    seen_ |= black;
    if (ticks_ < 255) ++ticks_;
    if (count(black) >= ROAD_PAD_SENSORS) full_ += dtMs;
    return false;
  }
  // gone over both ends of the bar: it is past. Else it may be hidden behind the road, half way
  return open_ && t_ - last_ >= ((seen_ & 0x81) == 0x81 ? ROAD_LINE_PAST_MS : ROAD_LINE_GAP_MS) && close();
}

void Follower::start(float speedPct, float mmPerS, Mode mode) {
  *this = Follower();
  mode_ = mode;
  speed_ = speedPct;
  mmPerS_ = guess_ = mmPerS;
}

void Follower::beginTurn(const Input& in) {
  yaw0_ = in.yaw;
  second_ = false;
  backs_ = 0;
  checkYaw_ = sideYaw_ = in.yaw;
  checkMs_ = 0;
  boost_ = 0;
  enter(Phase::TURN);
}

// Turn on the spot (dir +1 = left) at base %, with more power while ELXIE does not get round.
Output Follower::spin(const Input& in, int8_t dir, float base) {
  if (!in.yawOk) return {-ROAD_TURN_BLIND_PCT * dir, ROAD_TURN_BLIND_PCT * dir};
  checkMs_ += in.dtMs;
  if (checkMs_ >= ROAD_TURN_CHECK_MS) {
    const float dps = (in.yaw - checkYaw_) * dir * 1000.0f / checkMs_;
    if (dps < ROAD_TURN_SLOW_DPS) boost_ += 10;
    else if (dps > ROAD_TURN_FAST_DPS) boost_ -= 10;
    boost_ = clampPct(boost_, 0, ROAD_TURN_BOOST_PCT - ROAD_TURN_MIN_PCT);
    checkYaw_ = in.yaw;
    checkMs_ = 0;
  }
  const float pct = clampPct(clampPct(base, ROAD_TURN_MIN_PCT, TURN_MAX_SPEED) + boost_, 0, ROAD_TURN_BOOST_PCT);
  return {-pct * dir, pct * dir};
}

// On a circle: where the road is (lastPos_), with perhaps a strip of tape across it. The strip comes onto the bar at one end
// (at a slant), merges with the road and leaves at the other end. Merged, ELXIE goes round as on average before (hold_): its
// black would pull it to one side. Apart, ELXIE keeps to the road.
void Follower::overStrip(const Input& in) {
  const uint8_t n = count(in.black);
  const bool wide = n >= ROAD_BRANCH_SENSORS, apart = !wide && strip(in.black);
  if (wide || apart) {
    if (clearMs_ >= slowMs(ROAD_LINE_GAP_MS)) {  // a new one
      stripFrom_ = 0;
      merged_ = false;
    }
    clearMs_ = 0;
    if (!stripFrom_ && !merged_) {  // the black that is not the road: on which side of it?
      int8_t side = 0;
      for (uint8_t i = 0; i < 8; ++i) {
        const float off = i - (lastPos_ + 100) * 7 / 200;
        if ((in.black & (1u << i)) && fabsf(off) > 1.6f) side += off > 0 ? 1 : -1;
      }
      stripFrom_ = side < 0 ? -1 : side > 0 ? 1 : 0;
    }
  } else if (clearMs_ < ROAD_LINE_LONG_AGO) {
    clearMs_ += in.dtMs;
  }
  if (!apart && clearMs_ < slowMs(ROAD_LINE_GAP_MS)) merged_ = true;
  stripMs_ = wide ? stripMs_ + in.dtMs : 0;
  hold_ = n >= ROAD_PAD_SENSORS || (wide && stripMs_ <= slowMs(ROAD_LINE_HOLD_MS));
  if (hold_) {
    heldPos_ = in.position;
    return;
  }
  if (apart && merged_ && stripFrom_) {
    uint8_t i = stripFrom_ < 0 ? 0 : 7;
    while (!(in.black & (1u << i))) i = (uint8_t)(i - stripFrom_);
    lastPos_ = i * 200 / 7.0f - 100;
  }
  lastPos_ = tapeNear(in.line, lastPos_);
}

// The wheel on the outside of the bend faster, the inside one slower, by how far the tape is off the middle.
Output Follower::centre(const Input& in) {
  const bool rollIn = leaving_ && rollInMs_ < ROAD_LEAVE_MS;
  if (rollIn) rollInMs_ += in.dtMs;
  const bool tooFast = leaving_ && !rollIn;  // no looking for the road either: off it is off it
  if (in.seen) {
    if (mode_ == Mode::CIRCLE && in.line) {
      overStrip(in);
    } else if (count(in.black) < ROAD_PAD_SENSORS) {
      lastPos_ = in.position;  // over a start line: as before it
    }
    searching_ = false;
  } else if (!breaks_ && branchSide_ != 0 && mm_ < 2 * ROAD_AXLE_MM) {
    lastPos_ = branchSide_;  // it seemed to go on past a branch but ended: a hairpin, the branch was the road
  }
  if (!in.seen && hold_) {  // it was no strip but a sharp corner: the road went to that side
    hold_ = false;
    lastPos_ = heldPos_;
  }
  if (tooFast) searching_ = false;
  if (!tooFast && !in.seen && fabsf(lastPos_) >= (breaks_ ? ROAD_BREAK_SIDE : ROAD_CIRCLE_SIDE)) {  // a sharp bend: the tape slipped off this end
    if (!searching_) {
      searching_ = true;
      searchYaw_ = in.yaw;
      pidOn_ = false;
      sum_ = 0;
      checkYaw_ = in.yaw;
      checkMs_ = 0;
      boost_ = 0;
    }
    if (in.yawOk && fabsf(in.yaw - searchYaw_) >= (breaks_ ? ROAD_BREAK_DEG : ROAD_SEARCH_DEG)) {
      searchedOut_ = true;
      enter(Phase::LOST);
      return {};
    }
    trackMm_ = 0;  // coming back onto the tape at a slant is no branch
    return spin(in, lastPos_ < 0 ? 1 : -1, ROAD_TURN_MIN_PCT);
  }
  // PID. The error e is how far the tape is off the middle, -1 (left end of the bar) .. +1.
  const float e = lastPos_ / 100.0f, dt = in.dtMs / 1000.0f;
  if (!pidOn_) {
    pidOn_ = true;
    slow_ = e;
  }
  // I: a bend needs steering all the time. Let go when the tape is on the other side, so it does not push past the middle.
  if (e * sum_ < 0) sum_ = 0;
  sum_ = clampPct(sum_ + e * dt, -ROAD_PID_I_MAX / (pid_.i > 0 ? pid_.i : 1), ROAD_PID_I_MAX / (pid_.i > 0 ? pid_.i : 1));
  // D: how fast the tape moves under the bar, over about ROAD_PID_D_MS, as it steps from sensor to sensor.
  const float rate = (e - slow_) * 1000.0f / ROAD_PID_D_MS;
  slow_ += rate * dt;
  float corr = pid_.p * e + pid_.i * sum_ + pid_.d * rate;
  if (mode_ == Mode::CIRCLE) {
    // A circle needs the same steering all the way: learned, so that the tape is under the middle and not at the end of the bar.
    if (in.seen && !hold_ && !tooFast && stallMs_ < ROAD_STALL_MS / 2 && clearMs_ >= slowMs(ROAD_LINE_GAP_MS))
      turn_ = clampPct(turn_ + ROAD_TURN_GAIN * e * dt, -ROAD_TURN_MAX, ROAD_TURN_MAX);
    corr += turn_;
  }
  if (hold_) corr = avg_;
  else if (mode_ != Mode::CIRCLE || clearMs_ >= slowMs(ROAD_LINE_GAP_MS)) avg_ += (corr - avg_) * (dt / ROAD_STEER_AVG_S < 1 ? dt / ROAD_STEER_AVG_S : 1);
  if (tooFast) corr = clampPct(corr, -steerMax_, steerMax_);
  float v = rollIn ? ROAD_SPEED_SLOW : speed_;
  if (mode_ == Mode::CIRCLE && in.yawOk && !tooFast) {  // on a circle the heading always changes: if not, ELXIE is stuck, push on
    if (runMs_ < ROAD_STALL_WAIT_MS) runMs_ += in.dtMs;
    if (fabsf(in.yaw - stallYaw_) >= ROAD_STALL_DEG) {
      if (kickMs_ >= ROAD_KICK_MS) stallKick_ = 0;
      stallMs_ = 0;
      stallYaw_ = in.yaw;
    } else if ((stallMs_ += in.dtMs) >= (fabsf(in.outRight - in.outLeft) >= ROAD_STALL_STEER ? ROAD_STALL_MS : ROAD_STALL_SLOW_MS) && runMs_ >= ROAD_STALL_WAIT_MS) {
      stallMs_ = 0;
      stallKick_ = stallKick_ < kick_ ? kick_ : fminf(stallKick_ + ROAD_STALL_STEP, ROAD_STALL_MAX);
      kickMs_ = 0;
      if (pushes_ < 255) ++pushes_;
    }
    if (kickMs_ < ROAD_KICK_MS && stallKick_ > v) v = stallKick_;
  }
  if (kickMs_ < ROAD_KICK_MS) {
    kickMs_ += in.dtMs;
    if (kick_ > v) v = kick_;
  }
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
  if (phase_ != Phase::TRACK) {  // over a branch or in a corner: start afresh after it
    pidOn_ = false;
    sum_ = 0;
  }
  const Output straight{speed_, speed_};

  if (mode_ == Mode::CIRCLE) return centre(in);

  switch (phase_) {
    case Phase::TRACK: {
      if ((l || r) && trackMm_ >= ROAD_AFTER_TURN_MM) {
        left_ = l;
        right_ = r;
        ends_ = in.clear & 0x81;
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
      ends_ |= in.clear & 0x81;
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
        branchSide_ = left_ == right_ ? 0 : (left_ ? -100 : 100);
        enter(Phase::TRACK);
        return straight;
      }
      if (left_ && right_ && (ends_ == 0x01 || ends_ == 0x80)) {  // one of them is only a faint line
        left_ = ends_ == 0x01;
        right_ = !left_;
      }
      const bool t = left_ && right_;
      sign_ = t ? (ROAD_T_LEFT ? 1 : -1) : (left_ ? 1 : -1);
      decide(t ? (sign_ > 0 ? Choice::T_LEFT : Choice::T_RIGHT) : (sign_ > 0 ? Choice::LEFT : Choice::RIGHT));
      const uint8_t end = sign_ > 0 ? 0 : 7, next = sign_ > 0 ? 1 : 6, third = sign_ > 0 ? 2 : 5;
      square_ = t || fabsf(on_[end] - on_[next]) <= ROAD_SQUARE_MM || fabsf(on_[end] - on_[third]) <= 2 * ROAD_SQUARE_MM;
      left_ = t;  // both kept: the other way is worth a try
      right_ = t;
      rollTo_ = ROAD_AXLE_MM + cornerMm_ - (mmPerS_ > ROAD_COAST_MMPS ? (mmPerS_ - ROAD_COAST_MMPS) * ROAD_COAST_S : 0);
      rolls_ = 0;
      enter(Phase::ROLL);
      return straight;
    }

    case Phase::ROLL:  // the wheels over the corner
      if (mm_ < rollTo_ && phaseMs_ < ROAD_ROLL_MAX_MS) {
        const float v = speed_ < ROAD_CORNER_PCT ? speed_ : ROAD_CORNER_PCT;
        return {v, v};
      }
      enter(Phase::PAUSE);
      return {};

    case Phase::PAUSE:
      if (phaseMs_ >= ROAD_PAUSE_MS) {
        if (rolls_ == 0) {
          beginTurn(in);
        } else {  // go on with the turn
          checkYaw_ = sideYaw_ = in.yaw;
          checkMs_ = 0;
          boost_ = 0;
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
      if (square_ && in.yawOk && !(left_ && right_) && turned >= ROAD_CORNER_MAX_DEG && backs_ == 0) {  // turned past it
        checkYaw_ = sideYaw_ = in.yaw;
        checkMs_ = 0;
        boost_ = 0;
        ++backs_;
        enter(Phase::BACK);
        return {};
      }
      if (turned >= (left_ && right_ && !second_ ? ROAD_T_MAX_DEG : ROAD_TURN_MAX_DEG) || phaseMs_ >= ROAD_TURN_MAX_MS * (second_ ? 2u : 1u)) {
        if (left_ && right_ && !second_) {  // a T: the other way
          second_ = true;
          sign_ = (int8_t)-sign_;
          phaseMs_ = checkMs_ = 0;
          checkYaw_ = sideYaw_ = in.yaw;
          boost_ = 0;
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
      return spin(in, sign_, TURN_KP * (90.0f - turned));
    }

    case Phase::SETTLE:
      if (phaseMs_ < ROAD_PAUSE_MS) return {};
      if (in.yawOk) turned_ = (in.yaw - yaw0_) * sign_;
      trackMm_ = 0;
      if (in.black) {
        kickMs_ = 0;
        enter(Phase::TRACK);
      } else {  // turned on past it while stopping
        checkYaw_ = sideYaw_ = in.yaw;
        checkMs_ = 0;
        boost_ = 0;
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
      return spin(in, (int8_t)-sign_, ROAD_TURN_MIN_PCT);

    case Phase::LOST:
      return {};
  }
  return {};
}

}  // namespace road
