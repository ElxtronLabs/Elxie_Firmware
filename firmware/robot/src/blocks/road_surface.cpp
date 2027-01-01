#include "road_surface.h"

#include <math.h>

#include <algorithm>

#include "blocks_config.h"

static_assert(IR_DARK_IS_HIGH && LINE_IS_DARK, "the surface check expects dark tape and a raw reading that rises with it");

namespace road {

void SurfaceCheck::start(float yaw) {
  n_ = from_ = to_ = 0;
  leg_ = 0;
  noTurn_ = false;
  legEnd_[0] = legEnd_[1] = legEnd_[2] = target_ = 0;
  coast_ = ROAD_SURFACE_COAST_DEG;
  yaw0_ = checkYaw_ = yaw;
  boost_ = 0;
  legMs_ = checkMs_ = 0;
  pauseMs_ = 0;
}

// The heading with the tape under the two middle sensors, from the long turn. 0 (the start) if that is not clear.
float SurfaceCheck::tapeYaw() const {
  uint16_t lo = 0xFFFF, hi = 0;
  auto mid = [this](uint16_t k) { return (uint16_t)((raw_[3][k] + raw_[4][k]) / 2); };
  for (uint16_t k = from_; k < to_; ++k) {
    lo = std::min(lo, mid(k));
    hi = std::max(hi, mid(k));
  }
  if (to_ <= from_ || hi - lo < ROAD_SURFACE_MIN_RAW) return 0;
  const uint16_t dark = (uint16_t)(hi - (hi - lo) * 2 / 5);
  float first = 0, last = 0;
  bool any = false;
  for (uint16_t k = from_; k < to_; ++k) {
    if (mid(k) < dark) continue;
    if (!any) first = yawAt_[k];
    last = yawAt_[k];
    any = true;
  }
  const float at = (first + last) / 2;
  if (!any || fabsf(first - last) > ROAD_SURFACE_DEG) return 0;  // a crossing, or another tape
  return std::max(-ROAD_SURFACE_CENTRE_DEG, std::min(at, ROAD_SURFACE_CENTRE_DEG));
}

Output SurfaceCheck::update(float yaw, const uint16_t raw[8], uint32_t dtMs) {
  if (done()) return {};
  if (n_ < MAX_SAMPLES) {
    for (uint8_t i = 0; i < 8; ++i) raw_[i][n_] = raw[i];
    yawAt_[n_] = yaw - yaw0_;
    ++n_;
  }
  if (pauseMs_ > 0) {  // wheels at rest between two turns
    pauseMs_ = pauseMs_ > dtMs ? pauseMs_ - dtMs : 0;
    if (pauseMs_ == 0) {
      legEnd_[leg_] = yaw - yaw0_;
      coast_ = std::max(2.0f, std::min(fabsf(yaw - cutYaw_), ROAD_SURFACE_COAST_MAX));
      ++leg_;
      if (leg_ == 1) from_ = n_;
      if (leg_ == 2) {
        to_ = n_;
        target_ = tapeYaw();
      }
      legMs_ = checkMs_ = 0;
      checkYaw_ = yaw;
      boost_ = 0;
    }
    return {};
  }
  const float kTarget[3] = {ROAD_SURFACE_DEG, -ROAD_SURFACE_DEG, target_};
  const float dir = leg_ == 1 ? -1.0f : 1.0f;  // + = left
  legMs_ += dtMs;
  checkMs_ += dtMs;
  if ((yaw0_ + kTarget[leg_] - yaw) * dir <= coast_) {
    cutYaw_ = yaw;
    pauseMs_ = ROAD_PAUSE_MS;
    return {};
  }
  if (legMs_ >= ROAD_SURFACE_LEG_MS) {
    noTurn_ = true;
    leg_ = 3;
    return {};
  }
  if (checkMs_ >= ROAD_TURN_CHECK_MS) {  // more power while ELXIE does not get round, as in a corner
    const float dps = (yaw - checkYaw_) * dir * 1000.0f / checkMs_;
    if (dps < ROAD_TURN_SLOW_DPS) boost_ += 10;
    else if (dps > ROAD_TURN_FAST_DPS) boost_ -= 10;
    boost_ = std::max(0.0f, std::min(boost_, ROAD_TURN_BOOST_PCT - ROAD_TURN_MIN_PCT));
    checkYaw_ = yaw;
    checkMs_ = 0;
  }
  const float pct = ROAD_TURN_MIN_PCT + boost_;
  return {-pct * dir, pct * dir};
}

SurfaceResult SurfaceCheck::result(const uint16_t savedWhite[8], const uint16_t savedBlack[8], Surface* out) {
  if (noTurn_) return SurfaceResult::NO_TURN;
  if (n_ < 20) return SurfaceResult::NO_ROAD;
  // Per sensor, as a share of the saved calibration (0 = its white, 1 = its black): sensors can be compared.
  float table[8], tape[8], seen[8], rough[8];
  uint8_t saw = 0, count = 0, striped = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    uint16_t* a = raw_[i];
    {  // a tape is passed once in one turn (twice at a crossing); more dark stripes are the table's own
      const uint16_t lo = *std::min_element(a, a + n_), hi = *std::max_element(a, a + n_);
      bool on = false;
      uint8_t stripes = 0;
      for (uint16_t k = from_; k < to_ && hi - lo >= ROAD_SURFACE_MIN_RAW; ++k) {
        if (!on && a[k] > hi - (hi - lo) / 3) { on = true; ++stripes; }
        else if (on && a[k] < lo + (hi - lo) / 3) on = false;
      }
      if (stripes >= 3) ++striped;
    }
    std::sort(a, a + n_);
    const float w = savedWhite[i], span = std::max(200.0f, (float)savedBlack[i] - w);
    const uint16_t lo = a[n_ / 20], hi = a[n_ - 1 - n_ / 50];
    if (hi - lo >= ROAD_SURFACE_MIN_RAW) {
      const uint16_t mid = (uint16_t)((lo + hi) / 2);
      const uint16_t light = (uint16_t)(std::lower_bound(a, a + n_, mid) - a);  // readings of the table
      table[i] = (a[light / 2] - w) / span;
      rough[i] = (float)(a[light * 3 / 4] - a[light / 2]) / (hi - a[light / 2]);
      tape[i] = (hi - w) / span;
      saw |= (uint8_t)(1u << i);
      ++count;
    } else {
      table[i] = tape[i] = (a[n_ / 2] - w) / span;
      rough[i] = 0;
    }
  }
  // A tape under the bar passes at least 4 sensors, one of the two middle ones among them (on a pad they see no table).
  if (count < 4 || !(saw & 0x18)) return SurfaceResult::NO_ROAD;
  // The table and the tape as the sensors that saw both know them.
  uint8_t m = 0, roughOnes = 0;
  float tables[8];
  for (uint8_t i = 0; i < 8; ++i) {
    if (!(saw & (1u << i))) continue;
    tables[m] = table[i];
    seen[m++] = tape[i];
    if (rough[i] > ROAD_SURFACE_ROUGH) ++roughOnes;
  }
  if (roughOnes * 2 > count || striped * 2 > count) return SurfaceResult::UNCLEAR;
  std::sort(seen, seen + m);
  std::sort(tables, tables + m);
  const float dark = seen[m / 2], light = tables[m / 2];
  for (uint8_t i = 0; i < 8; ++i) {
    const float w = savedWhite[i], span = std::max(200.0f, (float)savedBlack[i] - w);
    const float t = table[i];
    float b = tape[i];
    if (!(saw & (1u << i))) {  // it saw only the table
      if (t > (light + dark) / 2) return SurfaceResult::NO_ROAD;  // only the tape: on a pad, its table is unknown
      b = dark;
    } else if (b - t < 0.6f * (dark - light)) {
      b = dark;  // it only touched the edge of the tape
    }
    float white = w + t * span, black = w + b * span;
    white += ROAD_SURFACE_MARGIN * (black - white);  // the table's grain stays below 0 %
    if (black < white + 200) black = white + 200;
    out->white[i] = (uint16_t)std::max(0.0f, std::min(white, 3800.0f));
    out->black[i] = (uint16_t)std::max((float)out->white[i] + 100, std::min(black, 4095.0f));
  }
  out->sawTape = saw;
  return SurfaceResult::OK;
}

}  // namespace road
