#include "grid_step.h"

namespace grid {

const char* resultName(Result r) {
  switch (r) {
    case RUNNING: return "running";
    case OK: return "ok";
    case NO_LINE: return "no line";
    case LINE_TOO_WIDE: return "line too wide";
    case TIMEOUT: return "timeout";
    case NOT_CALIBRATED: return "not calibrated (run gridcal speed)";
    case BAD_SPEED: return "speed out of range";
    case UNEVEN: return "gaps between lines differ too much";
  }
  return "?";
}

void Step::start(float mmPerS, float trimMm, bool calibrate, uint8_t speedPct) {
  calibrate_ = calibrate;
  speedPct_ = speedPct;
  mmPerS_ = calibrate ? 0 : mmPerS;
  trimMm_ = trimMm;
  // Step: a line already under the bar is the one to cross (ELXIE is short of the square).
  // Speed run: must see white first, so the dark START pad print under the bar never counts.
  armed_ = !calibrate;
  widthDone_ = true;  // nothing to measure until a line is crossed
  linesSeen_ = 0;
  offCount_ = onCount_ = 0;
  onFirstEff_ = 0;
  onFirstMs_ = 0;
  for (LineEvent& e : events_) e = {0, 0};
  elapsedMs_ = 0;
  effMs_ = lastLeadEff_ = 0;
  for (float& e : leadEff_) e = 0;
  lineWidthMm_ = spreadPct_ = 0;
  result_ = RUNNING;
  phase_ = SEEK;
  if (!calibrate && !(mmPerS > 0)) finish(NOT_CALIBRATED);
}

Output Step::finish(Result r) {
  phase_ = DONE;
  result_ = r;
  return {0, r};
}

Output Step::update(const Input& in) {
  if (phase_ == DONE) return {0, result_};
  elapsedMs_ += in.dtMs;
  if (elapsedMs_ > (calibrate_ ? GRID_CAL_TIMEOUT_MS : GRID_TIMEOUT_MS)) return finish(TIMEOUT);
  float frac = in.speedFrac < 0 ? 0 : in.speedFrac;
  if (frac > 1.5f) frac = 1.5f;
  const float effBefore = effMs_;
  effMs_ += frac * in.dtMs;

  // A reading describes where the bar was at the start of this tick (before this tick's travel).
  const bool black = in.lineCount >= GRID_LINE_MIN_SENSORS;
  if (black) {
    if (onCount_ == 0) {
      onFirstEff_ = effBefore;
      onFirstMs_ = elapsedMs_ - in.dtMs;
    }
    if (onCount_ < 255) ++onCount_;
  } else {
    onCount_ = 0;
  }
  const bool onLine = onCount_ >= 2;
  const bool clear = in.lineCount == 0;
  offCount_ = clear ? (uint8_t)(offCount_ < 255 ? offCount_ + 1 : 255) : 0;
  if (offCount_ >= 2) armed_ = true;

  // Width of the line just crossed (needs a known speed): from its leading edge to the first
  // clear reading. Far longer than a 2 cm line = not a grid line (tape, shadow, mat edge).
  if (!widthDone_ && mmPerS_ > 0) {
    const float since = mm(effMs_ - lastLeadEff_);
    if (offCount_ == 1) {
      lineWidthMm_ = mm(effBefore - lastLeadEff_);
      widthDone_ = true;
      if (lineWidthMm_ > GRID_LINE_MAX_MM) return finish(LINE_TOO_WIDE);
    } else if (since > GRID_LINE_MAX_MM && !clear) {
      return finish(LINE_TOO_WIDE);
    }
  }

  switch (phase_) {
    case SEEK: {
      if (armed_ && onLine) {
        if (linesSeen_ < kMaxLineEvents) events_[linesSeen_] = {onFirstMs_, in.lineCount};
        if (calibrate_ && linesSeen_ >= GRID_CAL_RUNUP_LINES && linesSeen_ - GRID_CAL_RUNUP_LINES < GRID_CAL_LINES)
          leadEff_[linesSeen_ - GRID_CAL_RUNUP_LINES] = onFirstEff_;
        lastLeadEff_ = onFirstEff_;
        ++linesSeen_;
        armed_ = false;
        widthDone_ = false;
        if (!calibrate_) {
          phase_ = FINISH;
        } else if (linesSeen_ >= GRID_CAL_RUNUP_LINES + GRID_CAL_LINES) {
          const float total = leadEff_[GRID_CAL_LINES - 1] - leadEff_[0];
          if (!(total > 0)) return finish(BAD_SPEED);
          mmPerS_ = (GRID_CAL_LINES - 1) * GRID_PITCH_MM * 1000.0f / total;
          float gMin = 1e9f, gMax = 0;
          for (uint8_t i = 1; i < GRID_CAL_LINES; ++i) {
            const float g = leadEff_[i] - leadEff_[i - 1];
            if (g < gMin) gMin = g;
            if (g > gMax) gMax = g;
          }
          spreadPct_ = (gMax - gMin) * 100.0f * (GRID_CAL_LINES - 1) / total;
          if (mmPerS_ < GRID_MMPS_MIN || mmPerS_ > GRID_MMPS_MAX) return finish(BAD_SPEED);
          if (spreadPct_ > GRID_CAL_MAX_SPREAD_PCT) return finish(UNEVEN);
          widthDone_ = true;  // the last line's width is not needed
          phase_ = FINISH;
        }
        break;
      }
      // Seek limit: one square plus margin from the start or the last line.
      if (mmPerS_ > 0) {
        if (mm(effMs_ - lastLeadEff_) > GRID_SEEK_MAX_MM) return finish(NO_LINE);
      } else if (effMs_ - lastLeadEff_ > GRID_CAL_GAP_MAX_MS) {  // speed run, speed not known yet
        return finish(NO_LINE);
      }
      break;
    }
    case FINISH: {
      const float remaining = afterLeadMm() + trimMm_ - mm(effMs_ - lastLeadEff_);
      if (remaining <= 0) return finish(OK);
      break;
    }
    case DONE:
      break;
  }
  return {(float)speedPct_, RUNNING};
}

float Step::gapMmPerS(uint8_t gap) const {
  if (gap + 1 >= GRID_CAL_LINES) return 0;
  const float g = leadEff_[gap + 1] - leadEff_[gap];
  return g > 0 && leadEff_[gap + 1] > 0 ? GRID_PITCH_MM * 1000.0f / g : 0;
}

uint8_t Nav::ahead() const {
  const int row = (square - 1) / GRID_SIZE, col = (square - 1) % GRID_SIZE;
  static const int dr[4] = {-1, 0, 1, 0}, dc[4] = {0, 1, 0, -1};
  const int r = row + dr[heading], c = col + dc[heading];
  if (r < 0 || r >= GRID_SIZE || c < 0 || c >= GRID_SIZE) return 0;
  return (uint8_t)(r * GRID_SIZE + c + 1);
}

bool Nav::forward() {
  const uint8_t next = ahead();
  if (!next) return false;
  square = next;
  return true;
}

const char* headingName(uint8_t h) {
  static const char* const kNames[4] = {"up", "right", "down", "left"};
  return h < 4 ? kNames[h] : "?";
}

}  // namespace grid
