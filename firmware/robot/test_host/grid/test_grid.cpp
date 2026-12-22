// Grid step on the PC: a simulated ELXIE (true speed, true sensor offset, coasting, motor
// ramp like Motion) drives over a simulated mat; checks where it stops.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <vector>

#include "grid_step.h"

static int g_fail = 0;
#define CHECK(c, ...)                                   \
  do {                                                  \
    if (!(c)) {                                         \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);       \
      printf(__VA_ARGS__);                              \
      printf("\n");                                     \
      ++g_fail;                                         \
    }                                                   \
  } while (0)

struct Band {
  float from, to;  // black, in axle coordinates of the bar (mm from the start square's centre)
};

// Column from square 14 up: bottom border below 14, lines 14/10, 10/6, 6/2, top border above 2.
static std::vector<Band> mat() {
  std::vector<Band> b;
  for (int k = -1; k < 4; ++k) {
    const float lead = GRID_SQUARE_MM / 2.0f + k * GRID_PITCH_MM;
    b.push_back({lead, lead + GRID_LINE_MM});
  }
  return b;
}

struct Sim {
  float vTrue = 150;      // mm/s at the step speed
  float offTrue = GRID_SENSOR_OFFSET_MM;
  float coastMm = 0;      // rolls on after stopping
  std::vector<Band> bands = mat();
  std::vector<float> noiseAt;  // bar positions with one noisy all-black reading
  float u = 0;            // axle position
  float out = 0;          // ramped motor output, %
  float lagS = 0;         // motors reach the commanded speed with this time constant (0 = at once)
  float vel = 0;          // actual speed, mm/s
  int stepsRun = 0;

  uint8_t lineCount(float bar) {
    for (const Band& b : bands)
      if (bar >= b.from && bar < b.to) return 8;
    for (float n : noiseAt)
      if (fabsf(bar - n) < 0.8f) return 8;
    return 0;
  }

  grid::Result run(grid::Step& st, float mmPerS, float trim, bool cal) {
    st.start(mmPerS, trim, cal, GRID_SPEED_DEFAULT);
    out = 0;
    vel = 0;
    for (int t = 0; t < 4000; ++t) {
      const uint32_t dt = 10;
      grid::Input in{lineCount(u + offTrue), out / GRID_SPEED_DEFAULT, dt};
      const grid::Output o = st.update(in);
      if (o.result != grid::RUNNING) {
        out = 0;
        vel = 0;
        u += coastMm;
        return o.result;
      }
      const float step = 400.0f * dt / 1000.0f;  // MOTOR_RAMP_PER_S
      out = o.speed > out ? fminf(o.speed, out + step) : o.speed;
      const float target = vTrue * out / GRID_SPEED_DEFAULT;
      vel = lagS > 0 ? vel + (target - vel) * fminf(1.0f, dt / 1000.0f / lagS) : target;
      u += vel * dt / 1000.0f;
    }
    return grid::TIMEOUT;
  }
};

// START pad: axle 140 mm below the bottom border's leading edge (bar on the pad's white).
static const float kPadU = -(GRID_SQUARE_MM / 2.0f + GRID_LINE_MM) - 140;

static void testSpeedCalibration() {
  for (float v : {80.0f, 150.0f, 300.0f}) {
    Sim s;
    s.vTrue = v;
    s.u = kPadU;
    grid::Step st;
    const grid::Result r = s.run(st, 0, 0, true);
    CHECK(r == grid::OK, "speed run at %.0f mm/s: %s", v, grid::resultName(r));
    CHECK(fabsf(st.mmPerS() - v) / v < 0.02f, "measured %.1f, true %.0f", st.mmPerS(), v);
    CHECK(st.linesCrossed() == GRID_CAL_RUNUP_LINES + GRID_CAL_LINES, "lines %u", st.linesCrossed());
    CHECK(fabsf(s.u - 3 * GRID_PITCH_MM) < 4, "speed run ends at %.1f, square 2 centre %d", s.u, 3 * GRID_PITCH_MM);
  }
}

static void testSlowMotors() {
  // Motors that take time to speed up (time constant 0.4 s). Timing from the first line after
  // a standing start (old run) gives uneven gaps; with the run-up line it's within 2 %.
  Sim s;
  s.lagS = 0.4f;
  s.u = kPadU;
  grid::Step st;
  const grid::Result r = s.run(st, 0, 0, true);
  CHECK(r == grid::OK, "slow motors, speed run: %s (gaps differ %.1f%%)", grid::resultName(r), st.gapSpreadPct());
  CHECK(fabsf(st.mmPerS() - s.vTrue) / s.vTrue < 0.02f, "slow motors: measured %.1f", st.mmPerS());
  printf("  slow motors (0.4 s): gaps differ %.1f%%, measured %.1f mm/s (true %.0f)\n", st.gapSpreadPct(),
         st.mmPerS(), s.vTrue);
  // The dark START print under the sensor bar at the start must not count as a line.
  Sim p;
  p.bands.push_back({kPadU + p.offTrue - 30, kPadU + p.offTrue + 10});
  p.u = kPadU;
  CHECK(p.run(st, 0, 0, true) == grid::OK && fabsf(p.u - 3 * GRID_PITCH_MM) < 4,
        "START print under the bar: ends %.1f from square 2", p.u - 3 * GRID_PITCH_MM);
}

static void testStepAndTrim() {
  Sim s;
  s.offTrue = 60;  // real sensor bar 12 mm further forward than the estimate
  s.coastMm = 8;
  grid::Step st;
  grid::Result r = s.run(st, s.vTrue, 0, false);
  CHECK(r == grid::OK, "step: %s", grid::resultName(r));
  const float err = s.u - GRID_PITCH_MM;  // past the centre (+) or short (-)
  CHECK(fabsf(err - (-4)) < 3, "untrimmed error %.1f (expected about -4)", err);
  CHECK(fabsf(st.lineWidthMm() - GRID_LINE_MM) < 4, "line width %.1f", st.lineWidthMm());
  // gridtrim <err>: trim -= err; then a fresh step from the start square
  const float trim = -err;
  Sim s2 = s;
  s2.u = 0;
  r = s2.run(st, s2.vTrue, trim, false);
  CHECK(r == grid::OK && fabsf(s2.u - GRID_PITCH_MM) < 2.5f, "trimmed step ends %.1f from centre",
        s2.u - GRID_PITCH_MM);
}

static void testNoDrift() {
  // Battery lower than at calibration: true speed 7 % below the calibrated value. Each step
  // is a bit short, but the error does not add up over 3 squares (re-sync on every line).
  Sim s;
  s.vTrue = 140;
  grid::Step st;
  float worst = 0;
  for (int n = 1; n <= 3; ++n) {
    const grid::Result r = s.run(st, 150, 0, false);
    CHECK(r == grid::OK, "step %d: %s", n, grid::resultName(r));
    const float err = s.u - n * GRID_PITCH_MM;
    worst = fmaxf(worst, fabsf(err));
    CHECK(fabsf(err) < 16, "step %d error %.1f", n, err);
  }
  printf("  7%% slow battery: worst stop error %.1f mm over 3 squares\n", worst);
}

static void testFailures() {
  grid::Step st;
  {
    Sim s;
    s.bands.clear();  // no lines at all
    CHECK(s.run(st, 150, 0, false) == grid::NO_LINE, "blank floor must give no line");
    CHECK(s.u < GRID_SEEK_MAX_MM + 10, "no-line stop at %.0f mm", s.u);
  }
  {
    Sim s;
    s.bands = {{GRID_SQUARE_MM / 2.0f, GRID_SQUARE_MM / 2.0f + 120}};  // 12 cm black (mat edge, tape)
    CHECK(s.run(st, 150, 0, false) == grid::LINE_TOO_WIDE, "12 cm black must be too wide");
  }
  {
    Sim s;
    CHECK(s.run(st, 0, 0, false) == grid::NOT_CALIBRATED, "step without speed must refuse");
    CHECK(s.u == 0, "must not move");
  }
  {
    Sim s;  // speed run with line 10/6 missing: one gap twice the other
    s.u = kPadU;
    s.bands.erase(s.bands.begin() + 2);
    const grid::Result r = s.run(st, 0, 0, true);
    CHECK(r == grid::UNEVEN, "missing line in the speed run: %s", grid::resultName(r));
  }
}

static void testNoiseAndStartOnLine() {
  grid::Step st;
  {
    Sim s;  // one noisy reading in the middle of the square must not count as the line
    s.noiseAt = {60};
    CHECK(s.run(st, 150, 0, false) == grid::OK && fabsf(s.u - GRID_PITCH_MM) < 3, "noise: stopped at %.1f", s.u);
  }
  {
    Sim s;  // placed short, bar already on the line: that line counts, stop in the next square
    s.u = GRID_SQUARE_MM / 2.0f + 5 - s.offTrue;
    CHECK(s.run(st, 150, 0, false) == grid::OK, "start on line");
    CHECK(fabsf(s.u - GRID_PITCH_MM) < 8, "start on line: stopped %.1f from the centre", s.u - GRID_PITCH_MM);
  }
}

static void testNav() {
  grid::Nav n;
  CHECK(n.square == 14 && n.heading == 0, "start");
  CHECK(n.ahead() == 10, "14 up -> %u", n.ahead());
  n.forward();
  n.forward();
  n.forward();
  CHECK(n.square == 2 && n.ahead() == 0 && !n.forward() && n.square == 2, "top edge");
  n.turn(true);
  CHECK(n.heading == 3 && n.ahead() == 1, "left from 2 -> %u", n.ahead());
  n.forward();
  CHECK(n.ahead() == 0, "1 left is off");
  n.turn(false);
  n.turn(false);
  CHECK(n.heading == 1 && n.ahead() == 2, "right from 1");
  n.square = 16;
  CHECK(n.ahead() == 0, "16 right is off");
  n.heading = 2;
  CHECK(n.ahead() == 0, "16 down is off");
  n.square = 6;
  CHECK(n.ahead() == 10, "6 down -> 10");
  // Mission squares from the Game Guide (start 14 up)
  grid::Nav m;
  m.forward(); m.forward(); m.forward();
  CHECK(m.square == 2, "2.3 cake = 2");
  grid::Nav a;
  a.forward(); a.forward(); a.turn(true); a.forward();
  CHECK(a.square == 5, "2.5 star = 5, got %u", a.square);
  grid::Nav b;
  b.turn(false); b.forward(); b.turn(true); b.forward(); b.forward();
  CHECK(b.square == 7, "2.6 target = 7, got %u", b.square);
}

int main() {
  printf("afterLead %.1f mm, pitch %d mm\n", grid::afterLeadMm(), GRID_PITCH_MM);
  testSpeedCalibration();
  testSlowMotors();
  testStepAndTrim();
  testNoDrift();
  testFailures();
  testNoiseAndStartOnLine();
  testNav();
  if (g_fail) {
    printf("grid tests: %d FAILED\n", g_fail);
    return 1;
  }
  printf("grid tests OK\n");
  return 0;
}
