// A simulated ELXIE (two wheels, 8 line sensors ahead of the axle) on roads of 20 mm tape.
// Swept over sensor spacing, real speed against the speed guess, and a crooked start.
// It has no wheel slip and no friction: the robot test still decides the ROAD_* values.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "blocks_config.h"
#include "road_follow.h"

using road::Choice;
struct Seg { float x0, y0, x1, y1; };
typedef std::vector<Seg> Road;

static bool onTape(const Road& r, float x, float y) {
  for (const Seg& s : r) {
    const float dx = s.x1 - s.x0, dy = s.y1 - s.y0, len = sqrtf(dx * dx + dy * dy);
    const float along = ((x - s.x0) * dx + (y - s.y0) * dy) / len, off = fabsf((x - s.x0) * dy - (y - s.y0) * dx) / len;
    if (off <= 10 && along >= -10 && along <= len + 10) return true;
  }
  return false;
}

struct Sim {
  float pitch = 10, speedErr = 1;  // sensor spacing (mm); real speed / the guess
  bool gyro = true;
  float stall = 35;                // % below which the wheels cannot turn ELXIE on the spot (30 did not)
  float x = 0, y = 0, h = 90;      // axle; degrees, 90 = up
  float yaw = 0, outL = 0, outR = 0, lastPos = 0;
  float v = 0, w = 0;              // real speed and turn rate: they lag behind the wheels
  int noLineMs = 0, padMs = 0, ms = 0;
  bool lost = false, pad = false;
  std::vector<Choice> choices;
  road::Follower f;

  void run(const Road& r, int maxMs, float speed = GRID_SPEED_DEFAULT) {
    const float mmps = ROAD_MMPS_PER_PCT * speed;
    f.start(speed, mmps);
    uint8_t told = 0;
    for (ms = 0; ms < maxMs && !lost && !pad; ms += 10) {
      const float c = cosf(h * (float)M_PI / 180), s = sinf(h * (float)M_PI / 180);
      road::Input in;
      uint8_t line[8];
      int n = 0;
      for (int i = 0; i < 8; ++i) {
        const float side = (3.5f - i) * pitch;  // + = left
        line[i] = i >= 6 ? 40 : 12;  // the floor; 40 = a line covered with white tape, worse than measured (23)
        if (onTape(r, x + c * GRID_SENSOR_OFFSET_MM - s * side, y + s * GRID_SENSOR_OFFSET_MM + c * side)) {
          line[i] = 95;
          ++n;
        }
      }
#ifdef OLD_VIEW  // as before 29 Dec: everything over 20 % is line
      float sum = 0, weighted = 0;
      for (int i = 0; i < 8; ++i) {
        if (line[i] >= LINE_THRESHOLD) in.black |= (uint8_t)(1u << i);
        if (line[i] > 20) { sum += line[i]; weighted += line[i] * (-100 + i * 200.0f / 7); }
      }
      const bool seen = sum > 0;
      if (seen) lastPos = weighted / sum;
      in.position = seen ? lastPos : (lastPos < 0 ? -100 : lastPos > 0 ? 100 : 0);
#else
      const road::View view = road::look(line);
      const bool seen = view.seen;
      in.black = view.black;
      if (seen) lastPos = view.position;
      in.position = seen ? lastPos : (lastPos < 0 ? -100 : lastPos > 0 ? 100 : 0);
#endif
      in.yaw = yaw; in.yawOk = gyro; in.outLeft = outL; in.outRight = outR; in.dtMs = 10;
      const road::Output o = f.update(in);
      if (f.choices() != told) { told = f.choices(); choices.push_back(f.lastChoice()); }
      // road_runner's own judgement
      if (f.lost()) lost = true;
      noLineMs = (seen || f.turning()) ? 0 : noLineMs + 10;
      padMs = (n >= ROAD_PAD_SENSORS && !f.turning() && ms >= ROAD_START_MS) ? padMs + 10 : 0;
      if (noLineMs >= ROAD_LOST_MS) lost = true;
      if (padMs >= ROAD_PAD_MM * 1000 / f.mmPerS()) pad = true;
      auto ramp = [](float out, float t) {  // as Motion::update
        const float st = MOTOR_RAMP_PER_S * 0.01f;
        if (t == 0) return 0.0f;
        if (out * t < 0) out = 0;
        return t > out ? fminf(t, out + st) : fmaxf(t, out - st);
      };
      outL = ramp(outL, o.left);
      outR = ramp(outR, o.right);
      const float k = ROAD_MMPS_PER_PCT * speedErr;
      const bool spot = outL * outR < 0;
      // 95 mm track; on the spot the tyres scrub: far slower (about 180 deg/s at 50 %)
      const float wTo = spot ? (fabsf(outR) < stall ? 0 : (outR - outL) * k * 0.3f / 95) : (outR - outL) * k / 95;
      v += ((outL + outR) / 2 * k - v) * 0.2f;  // about 50 ms behind
      w += (wTo - w) * 0.2f;
      h += w * 0.01f * 180 / (float)M_PI;
      yaw += w * 0.01f * 180 / (float)M_PI;
      x += v * 0.01f * cosf(h * (float)M_PI / 180);
      y += v * 0.01f * sinf(h * (float)M_PI / 180);
    }
  }
};

// Time to drive mm at the real speed: the same road length whatever the speed values are.
static int timeFor(int mm, float err = 1) { return (int)(mm * 1000.0f / (ROAD_MMPS_PER_PCT * GRID_SPEED_DEFAULT * err)); }
static int fails = 0, runs = 0;
template <class Check> static void sweep(const char* name, const Road& r, int mm, Check ok) {
  int bad = 0, total = 0;
  for (float pitch : {8.0f, 10.0f, 12.0f})
    for (float err : {0.55f, 1.0f, 1.3f})
      for (float x0 : {-6.0f, 0.0f, 6.0f})
        for (float h0 : {-5.0f, 0.0f, 5.0f}) {
          Sim s;
          s.pitch = pitch; s.speedErr = err; s.x = x0; s.h = 90 + h0;
          s.run(r, timeFor(mm, err));
          ++total;
          if (!ok(s)) {
            if (!bad++) printf("    first failure: pitch %.0f speed x%.1f x0 %.0f h0 %.0f -> x %.0f y %.0f h %.0f lost %d pad %d choices %zu last %s\n",
                               pitch, err, x0, h0, s.x, s.y, s.h, s.lost, s.pad, s.choices.size(), road::choiceName(s.f.lastChoice()));
          }
        }
  printf("  %-34s %d / %d\n", name, total - bad, total);
  runs += total;
  fails += bad;
}
// The first choice is c and ELXIE turns nowhere else (another "straight" over the same tape is harmless).
static bool one(const Sim& s, Choice c) {
  if (s.choices.empty() || s.choices[0] != c) return false;
  for (size_t i = 1; i < s.choices.size(); ++i) if (s.choices[i] != Choice::STRAIGHT) return false;
  return true;
}
// Driving along the road (a multiple of 90 degrees here), not across it.
static bool aligned(const Sim& s) { return fabsf(remainderf(s.h, 90)) < 15; }
static int turns(const Sim& s, Choice c) { int n = 0; for (Choice x : s.choices) n += x == c; return n; }

int main() {
  const Seg stem{0, 0, 0, 500};
  sweep("straight road", {{0, 0, 0, 5000}}, 1800, [](const Sim& s) { return !s.lost && !s.pad && s.choices.empty(); });
  sweep("corner left", {stem, {0, 500, -3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x < -200 && fabsf(s.y - 500) < 25 && aligned(s) && one(s, Choice::LEFT); });
  sweep("corner right", {stem, {0, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x > 200 && fabsf(s.y - 500) < 25 && aligned(s) && one(s, Choice::RIGHT); });
  const Choice t = ROAD_T_LEFT ? Choice::T_LEFT : Choice::T_RIGHT;
  sweep("end of a T", {stem, {-3000, 500, 3000, 500}}, 1500, [t](const Sim& s) { return !s.lost && !s.pad && fabsf(s.x) > 200 && fabsf(s.y - 500) < 25 && aligned(s) && one(s, t); });
  sweep("side road left", {{0, 0, 0, 5000}, {0, 500, -800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && one(s, Choice::STRAIGHT); });
  sweep("side road right", {{0, 0, 0, 5000}, {0, 500, 800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && one(s, Choice::STRAIGHT); });
  sweep("crossroads", {{0, 0, 0, 5000}, {-800, 500, 800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && one(s, Choice::STRAIGHT); });
  sweep("gap in the road: lost", {stem, {0, 800, 0, 3000}}, 1800, [](const Sim& s) { return s.lost && s.choices.empty(); });
  sweep("dead end: lost", {stem}, 1800, [](const Sim& s) { return s.lost && s.choices.empty(); });
  Road padRoad = {stem};
  for (int i = 0; i <= 4; ++i) padRoad.push_back({-50, 510.0f + i * 20, 50, 510.0f + i * 20});
  sweep("finish pad", padRoad, 1800, [](const Sim& s) { return s.pad && s.choices.empty(); });
  sweep("square track, more than a lap", {{0, -300, 0, 500}, {0, 500, -800, 500}, {-800, 500, -800, -300}, {-800, -300, 0, -300}}, 4600,
        [](const Sim& s) { return !s.lost && !s.pad && turns(s, Choice::LEFT) >= 4 && turns(s, Choice::RIGHT) + turns(s, Choice::T_RIGHT) + turns(s, Choice::T_LEFT) == 0 && s.yaw > 350; });
  // a gentle curve (300 mm radius) is no branch
  Road curve = {stem};
  for (int a = 0; a < 180; a += 5) {
    const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
    curve.push_back({-300 + 300 * cosf(p), 500 + 300 * sinf(p), -300 + 300 * cosf(q), 500 + 300 * sinf(q)});
  }
  sweep("curve, 30 cm radius", curve, 1100, [](const Sim& s) { return !s.pad && s.choices.empty() && s.yaw > 60; });
  // the grid mat (5 x 5 lines, 295 mm apart): straight over the crossings, right at the edge, round and
  // round. The left lower corner of the mat is at -295, -100.
  Road mat;
  for (int i = 0; i < 5; ++i) {
    mat.push_back({-295.0f + i * 295, -100, -295.0f + i * 295, 1080});
    mat.push_back({-295, -100.0f + i * 295, 885, -100.0f + i * 295});
  }
  sweep("grid mat, 6 m", mat, 6000, [](const Sim& s) {
    return !s.lost && !s.pad && s.x > -330 && s.x < 920 && s.y > -135 && s.y < 1115 && turns(s, Choice::LEFT) + turns(s, Choice::T_LEFT) == 0;
  });
  // no gyro: a corner still works, by time
  Sim s; s.gyro = false;
  s.run({stem, {0, 500, -3000, 500}}, timeFor(1500));
  ++runs;
  if (s.lost || s.x > -200) { ++fails; printf("  corner without gyro FAILED\n"); }
  // needs 60 % to turn: the power goes up until it does
  for (float stall : {45.0f, 60.0f, 80.0f}) {
    Sim h; h.stall = stall;
    h.run({stem, {0, 500, -3000, 500}}, timeFor(1500));
    ++runs;
    if (h.lost || h.x > -150) { ++fails; printf("  corner with stall %.0f%% FAILED\n", stall); }
  }
  // cannot turn at all: gives up soon, wheels off
  Sim z; z.stall = 200;
  z.run({stem, {0, 500, -3000, 500}}, 20000);
  ++runs;
  if (!z.lost || !z.f.stuck() || z.ms > 6000) { ++fails; printf("  stuck FAILED (%d ms)\n", z.ms); }
  if (fails) { printf("road follow: %d of %d runs FAILED\n", fails, runs); return 1; }
  printf("road follow tests passed (%d runs)\n", runs);
}
