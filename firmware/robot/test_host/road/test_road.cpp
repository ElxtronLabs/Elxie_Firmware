// A simulated ELXIE (two wheels, 8 line sensors ahead of the axle) on roads of 20 mm tape.
// Swept over sensor spacing, real speed against the speed guess, and a crooked start.
// It has no wheel slip and no friction: the robot test still decides the ROAD_* values.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "blocks_config.h"
#include "road_follow.h"
#include "../games/missions/adventure4/Adventure4Config.h"

using road::Choice;
static float kSpeed = ROAD_TABLE_SPEED;  // % of all missions but 4.5 / 4.6
struct Seg { float x0, y0, x1, y1; };
typedef std::vector<Seg> Road;

// The middle of the tape is this far away (mm).
static float tapeDistance(const Road& r, float x, float y) {
  float best = 1e6f;
  for (const Seg& s : r) {
    const float dx = s.x1 - s.x0, dy = s.y1 - s.y0;
    const float t = fminf(1, fmaxf(0, ((x - s.x0) * dx + (y - s.y0) * dy) / (dx * dx + dy * dy)));
    best = fminf(best, hypotf(x - s.x0 - t * dx, y - s.y0 - t * dy));
  }
  return best;
}

static Road g_faint;
static bool g_breaks = false;
struct Sim {
  float pitch = 10, speedErr = 1;  // sensor spacing (mm); real speed / the guess
  bool gyro = true;
  road::Mode mode = road::Mode::ANY;
  float rightGain = 1;             // the right wheel against the left
  float stall = 35;                // % below which the wheels cannot turn ELXIE on the spot (30 did not)
  bool heldCorner = false;         // held on the spot until the wheels have pushed both ways
  int pushed = 0;
  float x = 0, y = 0, h = 90;      // axle; degrees, 90 = up
  float yaw = 0, outL = 0, outR = 0, lastPos = 0;
  float v = 0, w = 0;              // real speed and turn rate: they lag behind the wheels
  int noLineMs = 0, padMs = 0, ms = 0;
  bool lost = false, pad = false;
  int gapMs = 0;
  std::vector<Choice> choices;
  road::CurveCounter curves;
  road::LineCounter line;          // start line crossings: the heading at each, the speed measured
  std::vector<float> lines, speeds;
  float noise = 0;                 // on every sensor reading
  unsigned seed = 1;
  road::Follower f;
  bool breaks = g_breaks;
  float steer = 1;                 // a real ELXIE turns less than the wheels' difference says: about a third at Slow
  float stickAt = -1, stickPct = 0;  // stuck after this many degrees, until a wheel pushes this hard (%)
  float side = 0; int sideN = 0;   // where the tape was under the bar on average, after 3 s
  float leave = -1;                // 4.5 / 4.6: too fast, at most this much steering

  void run(const Road& r, int maxMs, float speed = kSpeed) {
    const float mmps = ROAD_MMPS_PER_PCT * speed;
    f.start(speed, mmps, mode);
    f.setBreaks(breaks);
    if (leave >= 0) f.setLeave(leave);
    uint8_t told = 0;
    curves.start(yaw, mission::cfg::ROAD_CURVE_MIN_DEG);
    for (ms = 0; ms < maxMs && !lost && !pad; ms += 10) {
      const float c = cosf(h * (float)M_PI / 180), s = sinf(h * (float)M_PI / 180);
      road::Input in;
      uint8_t line[8];
      int n = 0;
      for (int i = 0; i < 8; ++i) {
        const float side = (3.5f - i) * pitch;  // + = left
        // 85 over the tape, about 35 a sensor beside it, the table 15
        const float d = tapeDistance(r, x + c * GRID_SENSOR_OFFSET_MM - s * side, y + s * GRID_SENSOR_OFFSET_MM + c * side);
        line[i] = (uint8_t)fminf(85, fmaxf(15, 85 - (d - 4) * 8));
        if (!g_faint.empty()) {  // a covered line of the mat: 62 at most
          const float q = tapeDistance(g_faint, x + c * GRID_SENSOR_OFFSET_MM - s * side, y + s * GRID_SENSOR_OFFSET_MM + c * side);
          line[i] = (uint8_t)fmaxf(line[i], fminf(62, 62 - (q - 4) * 8));
        }
        if (noise > 0) {
          seed = seed * 1103515245u + 12345u;
          line[i] = (uint8_t)fminf(100, fmaxf(0, line[i] + (((seed >> 16) & 1023) / 511.5f - 1) * noise));
        }
        n += line[i] >= LINE_THRESHOLD;
      }
      const road::View view = road::look(line);
      in.seen = view.seen;
      if (this->line.update(view.black, 10)) { lines.push_back(yaw); if (this->line.mmPerS() > 0) speeds.push_back(this->line.mmPerS()); }
      in.line = line;
      const bool seen = view.seen;
      in.black = view.black;
      in.clear = view.clear;
      if (seen) lastPos = view.position;
      in.position = seen ? lastPos : (lastPos < 0 ? -100 : lastPos > 0 ? 100 : 0);
      if (seen && ms > 3000 && n < 5) { side += view.position; ++sideN; }
      in.yaw = yaw; in.yawOk = gyro; in.outLeft = outL; in.outRight = outR; in.dtMs = 10;
      const road::Output o = f.update(in);
      if (f.choices() != told) { told = f.choices(); choices.push_back(f.lastChoice()); }
      // road_runner's own judgement
      if (f.lost()) lost = true;
      noLineMs = (seen || f.turning()) ? 0 : noLineMs + 10;
      if (n >= ROAD_PAD_SENSORS && !f.turning() && ms >= ROAD_START_MS) { padMs += 10; gapMs = 0; }
      else if (f.turning() || (gapMs += 10) > ROAD_PAD_GAP_MS) padMs = 0;
      else if (padMs > 0) padMs += 10;
      if (noLineMs >= (leave >= 0 && ms >= ROAD_LEAVE_MS ? ROAD_LEAVE_LOST_MS : f.searching() ? ROAD_CIRCLE_SEARCH_MS : ROAD_LOST_MS)) lost = true;
      if (padMs >= (mode == road::Mode::CIRCLE ? ROAD_NO_ROAD_MS : ROAD_PAD_MM * 1000 / f.mmPerS())) pad = true;
      auto ramp = [](float out, float t) {  // as Motion::update
        const float st = MOTOR_RAMP_PER_S * 0.01f;
        if (t == 0) return 0.0f;
        if (out * t < 0) out = 0;
        return t > out ? fminf(t, out + st) : fmaxf(t, out - st);
      };
      outL = ramp(outL, o.left);
      outR = ramp(outR, o.right);
      const float k = ROAD_MMPS_PER_PCT * speedErr;
      const float wr = outR * rightGain;
      const bool spot = outL * outR < 0;
      if (spot && fabsf(outR) > 60) pushed |= outR > 0 ? 1 : 2;
      const bool held = heldCorner && pushed != 3;
      // 95 mm track; on the spot the tyres scrub: far slower (about 180 deg/s at 50 %)
      const float wTo = spot ? (held || fabsf(outR) < stall ? 0 : (wr - outL) * k * 0.3f / 95) : (wr - outL) * k / 95 * steer;
      if (stickAt >= 0 && fabsf(yaw) >= stickAt) {
        if (fmaxf(outL, outR) >= stickPct) stickAt = -1;
        else { outL = o.left; outR = o.right; v = w = 0; continue; }
      }
      v += ((outL + wr) / 2 * k - v) * 0.2f;  // about 50 ms behind
      w += (wTo - w) * 0.2f;
      h += w * 0.01f * 180 / (float)M_PI;
      yaw += w * 0.01f * 180 / (float)M_PI;
      curves.update(yaw, 10);
      x += v * 0.01f * cosf(h * (float)M_PI / 180);
      y += v * 0.01f * sinf(h * (float)M_PI / 180);
    }
    curves.finish(yaw);
  }
};

// Time to drive mm at the real speed: the same road length whatever the speed values are.
static int timeFor(int mm, float err = 1) { return (int)(mm * 1000.0f / (ROAD_MMPS_PER_PCT * kSpeed * err)); }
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
  for (int i = 0; i <= 16; ++i) padRoad.push_back({-50, 510.0f + i * 5, 50, 510.0f + i * 5});  // solid black
  sweep("finish pad", padRoad, 1800, [](const Sim& s) { return s.pad && s.choices.empty(); });
  Road strips = {stem};  // strips of tape across the road with 4 mm gaps
  for (int i = 0; i < 4; ++i) for (int k = 0; k <= 4; ++k) strips.push_back({-50, 510.0f + i * 28 + k * 5, 50, 510.0f + i * 28 + k * 5});
  sweep("finish pad with gaps", strips, 1800, [](const Sim& s) { return s.pad; });
  sweep("square track, more than a lap", {{0, -300, 0, 500}, {0, 500, -800, 500}, {-800, 500, -800, -300}, {-800, -300, 0, -300}}, 4600,
        [](const Sim& s) { return !s.lost && !s.pad && turns(s, Choice::LEFT) >= 4 && turns(s, Choice::RIGHT) + turns(s, Choice::T_RIGHT) + turns(s, Choice::T_LEFT) == 0 && s.yaw > 350; });
  // a gentle curve (300 mm radius) is no branch
  Road curve = {stem};
  for (int a = 0; a < 180; a += 5) {
    const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
    curve.push_back({-300 + 300 * cosf(p), 500 + 300 * sinf(p), -300 + 300 * cosf(q), 500 + 300 * sinf(q)});
  }
  sweep("curve, 30 cm radius", curve, 1100, [](const Sim& s) { return !s.pad && s.choices.empty() && s.yaw > 60; });
  // Missions 4.2 and 4.1: hand-made circles, both ways, analog readings as measured on a wooden table, unequal wheels.
  int laps = 0, rings = 0;
  const char* const kRing[] = {"round, 10 cm", "round, 20 cm", "oval, 12 x 25 cm", "six corners, 15 cm", "wobbly, 18 cm", "square, 30 cm side"};
  for (road::Mode mode : {road::Mode::CIRCLE, road::Mode::ANY})
  for (int shape = 0; shape < 6; ++shape) {
    int ok = 0, n = 0;
    for (int dir : {1, -1})
      for (float pitch : {8.0f, 10.0f, 12.0f})
        for (float err : {0.55f, 1.0f, 1.3f})
          for (float weak : {0.8f, 1.0f, 1.25f}) {  // the right wheel against the left
            std::vector<float> px, py;
            for (int a = 0; a < 360; a += shape == 3 ? 60 : shape == 5 ? 90 : 5) {
              const float t = (a + (shape == 5 ? 45 : shape == 3 ? 30 : 0)) * (float)M_PI / 180;
              const float rad = shape == 0 ? 100 : shape == 1 ? 200 : shape == 3 ? 150 : shape == 4 ? 180 + 18 * sinf(5 * t) : 212;
              px.push_back(dir * (shape == 2 ? 120 * cosf(t) : rad * cosf(t)));
              py.push_back(shape == 2 ? 250 * sinf(t) : rad * sinf(t));
            }
            Road ring;
            float around = 0;
            for (size_t i = 0; i < px.size(); ++i) {
              const size_t k = (i + 1) % px.size();
              ring.push_back({px[i], py[i], px[k], py[k]});
              around += hypotf(px[k] - px[i], py[k] - py[i]);
            }
            Sim c;
            c.mode = mode; c.pitch = pitch; c.speedErr = err; c.rightGain = weak;
            c.x = dir * (shape == 5 ? 150 : shape == 3 ? 130 : shape == 0 ? 100 : shape == 1 ? 200 : shape == 2 ? 120 : 180);
            c.run(ring, (int)(around * (mode == road::Mode::ANY ? 5.0f : 2.5f) * 1000 / (ROAD_MMPS_PER_PCT * kSpeed * err)), kSpeed);
            ++n;
            const bool good = !c.lost && !c.pad && (mode == road::Mode::ANY || c.choices.empty()) && c.yaw * dir >= 700;  // 2 laps, the right way
            if (!good && ok == n - 1) printf("    first failure: dir %d pitch %.0f speed x%.2f right x%.2f -> lost %d pad %d yaw %.0f after %d ms\n", dir, pitch, err, weak, c.lost, c.pad, c.yaw, c.ms);
            ok += good;
          }
    printf("  %s %-30s %d / %d\n", mode == road::Mode::ANY ? "4.1" : "4.2", kRing[shape], ok, n);
    laps += ok;
    rings += n;
  }
  // stuck on a circle: no push while ELXIE still sets off, then one
  {
    road::Follower f;
    f.start(12, 144, road::Mode::CIRCLE);
    road::Input in;
    in.seen = in.yawOk = true; in.dtMs = 10; in.position = 50; in.black = 0x60; in.outLeft = 20; in.outRight = 4;
    int first = 0;
    for (int ms = 10; ms <= 3000 && !first; ms += 10) { f.update(in); if (f.pushes()) first = ms; }
    ++runs;
    if (first < ROAD_STALL_WAIT_MS || first > ROAD_STALL_WAIT_MS + 50) { ++fails; printf("  first stall push after %d ms FAILED\n", first); }
  }
  // the tape gone: from under the middle (lifted) no search; off one end, turn on the spot to that side
  for (float at : {-90.0f, 0.0f, 90.0f}) {
    road::Follower f;
    f.start(10, 120, road::Mode::CIRCLE);
    road::Input in;
    in.yawOk = true; in.dtMs = 10; in.position = at;
    const road::Output on = f.update(in);  // still seen: that side's wheel slower
    in.seen = false; in.position = at < 0 ? -100 : at > 0 ? 100 : 0;
    const road::Output off = f.update(in);
    ++runs;
    const bool good = at == 0 ? !f.searching() && on.left == on.right && off.left == off.right
                              : f.searching() && (on.right - on.left) * at < 0 && off.left * at > 0 && off.right * at < 0;
    if (!good) { ++fails; printf("  4.2 tape gone at %.0f FAILED\n", at); }
  }
  runs += rings;
  fails += rings - laps;
  // Bends of any angle, both ways, and hand-made junctions.
  for (int deg : {30, 45, 60, 90, 120}) {
    for (int dir : {1, -1}) {
      const float a = (90 + dir * deg) * (float)M_PI / 180;
      const Road bend = {stem, {0, 500, 3000 * cosf(a), 500 + 3000 * sinf(a)}};
      char name[40];
      snprintf(name, sizeof name, "4.1 bend, %d degrees %s", deg, dir > 0 ? "left" : "right");
      sweep(name, bend, 1300, [&](const Sim& s) { return !s.lost && !s.pad && fabsf(s.yaw - dir * deg) < 20 && tapeDistance(bend, s.x, s.y) < 25 && hypotf(s.x, s.y - 500) > 200; });
    }
  }
  sweep("4.1 straight road", {{0, 0, 0, 5000}}, 1800, [](const Sim& s) { return !s.lost && !s.pad && s.choices.empty(); });
  sweep("4.1 end of a T", {stem, {-3000, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && fabsf(s.x) > 200 && fabsf(s.y - 500) < 25; });
  sweep("4.1 side road left", {{0, 0, 0, 5000}, {0, 500, -800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && fabsf(s.x) < 25; });
  sweep("4.1 side road right", {{0, 0, 0, 5000}, {0, 500, 800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && fabsf(s.x) < 25; });
  sweep("4.1 crossroads", {{0, 0, 0, 5000}, {-800, 500, 800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && fabsf(s.x) < 25; });
  sweep("4.1 dead end: lost", {stem}, 1800, [](const Sim& s) { return s.lost; });
  {
    Road zig;  // a zigzag of 20 cm pieces, 70 degrees at each bend
    float x = 0, y = 0;
    for (int k = 0; k < 12; ++k) {
      const float a = (k == 0 ? 90 : k % 2 ? 125 : 55) * (float)M_PI / 180;
      zig.push_back({x, y, x + 200 * cosf(a), y + 200 * sinf(a)});
      x = zig.back().x1; y = zig.back().y1;
    }
    sweep("4.1 zigzag, 1.4 m", zig, 1500, [&](const Sim& s) { return !s.lost && !s.pad && tapeDistance(zig, s.x, s.y) < 30 && s.y > 700; });
  }
  // the mat with covered lines: a left corner with a faint line going right is a left corner, and the other way round
  g_faint = {{0, 500, 3000, 500}};
  sweep("corner left, faint line right", {stem, {0, 500, -3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x < -200 && fabsf(s.y - 500) < 25; });
  g_faint = {{0, 500, -3000, 500}};
  sweep("corner right, faint line left", {stem, {0, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x > 200 && fabsf(s.y - 500) < 25; });
  g_faint.clear();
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
  // the pushes: at the start and after each corner, then back to the set speed
  {
    road::Follower f;
    f.start(12, 144);
    road::Input in;
    in.yawOk = true; in.dtMs = 10; in.black = 0x18;
    float first = 0, later = 0;
    for (int ms = 0; ms < 1000; ms += 10) {
      const road::Output o = f.update(in);
      if (ms == 50) first = o.left;
      if (ms == 500) later = o.left;
    }
    ++runs;
    if (first != ROAD_KICK_PCT || later != 12) { ++fails; printf("  push FAILED: %.0f then %.0f\n", first, later); }
  }
  // 4.4: at a break ELXIE says it is lost, wherever the tape was under the bar, and never turns to the road it came on
  g_breaks = true;
  sweep("4.4 break: lost", {stem, {0, 800, 0, 3000}}, 1800, [](const Sim& s) { return s.lost && s.choices.empty() && fabsf(s.yaw) < 60; });
  sweep("4.4 break after a bend", {stem, {0, 500, -140, 740}, {-300, 1010, -900, 2050}}, 1800, [](const Sim& s) { return s.lost && fabsf(s.yaw) < 90 && s.y > 550; });
  sweep("4.4 slanted break", {stem, {0, 500, 12, 520}, {60, 800, 60, 3000}}, 1800, [](const Sim& s) { return s.lost && fabsf(s.yaw) < 70; });
  sweep("4.4 mended road", {{0, 0, 0, 3000}}, 1800, [](const Sim& s) { return !s.lost; });
  sweep("4.4 bend, 45 degrees", {stem, {0, 500, -2121, 2621}}, 1300, [](const Sim& s) { return !s.lost && fabsf(s.yaw - 45) < 20; });
  g_breaks = false;
  // a start line across the circle (4.2) does not throw ELXIE off it
  {
    Road ring = {{140, 60, 260, 60}};
    for (int a = 0; a < 360; a += 5) {
      const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
      ring.push_back({200 * cosf(p), 200 * sinf(p), 200 * cosf(q), 200 * sinf(q)});
    }
    int ok = 0, n = 0;
    for (int dir : {1, -1})
      for (float pitch : {8.0f, 10.0f, 12.0f})
        for (float err : {0.55f, 1.0f, 1.3f}) {
          Sim c; c.mode = road::Mode::CIRCLE; c.pitch = pitch; c.speedErr = err; c.x = 200; c.h = dir * 90;
          c.run(ring, (int)(1257 * 2.5f * 1000 / (ROAD_MMPS_PER_PCT * kSpeed * err)));
          ++n;
          ok += !c.lost && !c.pad && c.yaw * dir >= 700;
        }
    printf("  %-34s %d / %d\n", "4.2 circle with a start line", ok, n);
    runs += n;
    fails += n - ok;
  }
  // The same at a slant, both ways, 10 cm ahead of the start: on the road, every crossing counted once, a lap = 360 degrees.
  for (float radius : {150.0f, 220.0f, 290.0f})
    for (int slant : {-40, -30, -20, -10, 0, 10, 20, 30, 40}) {
      int ok = 0, n = 0;
      for (int dir : {1, -1})
        for (float pitch : {8.0f, 10.0f})
          for (float err : {0.55f, 1.0f, 1.3f}) {
            Road ring;
            for (int a = 0; a < 360; a += 5) {
              const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
              ring.push_back({radius * cosf(p), radius * sinf(p), radius * cosf(q), radius * sinf(q)});
            }
            const float at = dir * 150 / radius, t = at + slant * (float)M_PI / 180;
            ring.push_back({radius * cosf(at) - 60 * cosf(t), radius * sinf(at) - 60 * sinf(t), radius * cosf(at) + 60 * cosf(t), radius * sinf(at) + 60 * sinf(t)});
            Sim c; c.mode = road::Mode::CIRCLE; c.pitch = pitch; c.speedErr = err; c.x = radius; c.h = dir * 90;
            c.run(ring, (int)(2 * (float)M_PI * radius * 2.4f * 1000 / (ROAD_MMPS_PER_PCT * kSpeed * err)));
            bool good = !c.lost && !c.pad && c.yaw * dir >= 700 && c.lines.size() >= 2 && c.lines.size() <= 3;
            for (size_t k = 1; k < c.lines.size(); ++k) good &= fabsf(fabsf(c.lines[k] - c.lines[k - 1]) - 360) <= 25;
            for (float v : c.speeds) good &= v > 0.55f * 144 * err && v < 2.2f * 144 * err;
            if (!good && ok == n) printf("    first failure: dir %d pitch %.0f speed x%.2f -> lost %d yaw %.0f, %zu lines, last speed x%.2f\n", dir, pitch, err, c.lost, c.yaw, c.lines.size(), c.speeds.empty() ? 0 : c.speeds.back() / (144 * err));
            ++n;
            ok += good;
          }
      printf("  start line, %.0f mm circle, slant %3d  %d / %d\n", radius, slant, ok, n);
      runs += n;
      fails += n - ok;
    }
  // Creeping, a long strip, a crooked start, uneven wheels, noisy sensors: ELXIE does not take the strip for the road.
  {
    int ok = 0, n = 0;
    for (int slant : {-40, -30, -15, 0, 15, 30, 40})
      for (int dir : {1, -1})
        for (float pitch : {8.0f, 10.0f})
          for (float err : {0.35f, 0.55f, 1.0f})
            for (float pct : {(float)ROAD_SPEED_SLOW, (float)ROAD_SPEED_MEDIUM}) {
              const float radius = 290;
              Road ring;
              for (int a = 0; a < 360; a += 5) {
                const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
                ring.push_back({radius * cosf(p), radius * sinf(p), radius * cosf(q), radius * sinf(q)});
              }
              const float at = dir * 130 / radius, t = at + slant * (float)M_PI / 180;
              ring.push_back({radius * cosf(at) - 140 * cosf(t), radius * sinf(at) - 140 * sinf(t), radius * cosf(at) + 60 * cosf(t), radius * sinf(at) + 60 * sinf(t)});
              Sim c; c.mode = road::Mode::CIRCLE; c.pitch = pitch; c.speedErr = err; c.x = radius; c.noise = 8; c.seed = 13 + 77 * n;
              c.h = dir * 90 + (n % 2 ? 12 : -12); c.rightGain = n % 4 < 2 ? 0.9f : 1.1f;
              c.run(ring, (int)(2 * (float)M_PI * radius * 2.4f * 1000 / (ROAD_MMPS_PER_PCT * pct * err)), pct);
              const bool good = !c.lost && !c.pad && c.yaw * dir >= 700 && c.lines.size() >= 2 && c.lines.size() <= 3;
              if (!good && ok == n) printf("    first failure: slant %d dir %d pitch %.0f speed %.0f x%.2f -> lost %d yaw %.0f, %zu lines\n", slant, dir, pitch, pct, err, c.lost, c.yaw, c.lines.size());
              ++n;
              ok += good;
            }
    printf("  start line, rough and slow          %d / %d\n", ok, n);
    runs += n;
    fails += n - ok;
  }
  // ELXIE as it really steers, both ways round: the tape comes to the middle, and when it gets stuck it pushes on.
  for (float radius : {150.0f, 290.0f})
    for (float pct : {(float)ROAD_SPEED_SLOW, (float)ROAD_SPEED_MEDIUM}) {
      if (radius < 200 && pct > ROAD_SPEED_SLOW) continue;
      int ok = 0, n = 0;
      float worst = 0;
      for (int dir : {1, -1})
        for (float steer : {0.25f, 0.35f, 0.5f, 1.0f})
          for (float pitch : {8.0f, 10.0f})
            for (float weak : {0.9f, 1.0f, 1.1f})
              for (float err : {0.7f, 1.0f})
              for (float stick : {-1.0f, 165.0f}) {
                if (radius < 200 && steer < 0.3f) continue;  // one wheel stopped is not enough for it
                Road ring;
                for (int a = 0; a < 360; a += 5) {
                  const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
                  ring.push_back({radius * cosf(p), radius * sinf(p), radius * cosf(q), radius * sinf(q)});
                }
                const float at = dir * 130 / radius;
                ring.push_back({(radius - 60) * cosf(at), (radius - 60) * sinf(at), (radius + 60) * cosf(at), (radius + 60) * sinf(at)});
                Sim c; c.mode = road::Mode::CIRCLE; c.pitch = pitch; c.x = radius; c.h = dir * 90; c.steer = steer; c.rightGain = weak; c.speedErr = err;
                c.noise = 5; c.seed = 7 + 31 * n; c.stickAt = stick; c.stickPct = 36;
                c.run(ring, (int)(2 * (float)M_PI * radius * 2.5f * 1000 / (ROAD_MMPS_PER_PCT * pct * err)) + 3000, pct);
                const float off = c.sideN ? fabsf(c.side / c.sideN) : 100;
                worst = fmaxf(worst, off);
                const bool good = !c.lost && !c.pad && c.yaw * dir >= 700 && off < 25 && c.lines.size() >= 2 && (stick > 0 || !c.f.pushes());
                if (!good && ok == n) printf("    first failure: dir %d steer %.2f pitch %.0f right x%.1f speed x%.1f stick %.0f -> lost %d yaw %.0f after %d ms, tape at %.0f, %zu lines, %d pushes\n", dir, steer, pitch, weak, err, stick, c.lost, c.yaw, c.ms, off, c.lines.size(), c.f.pushes());
                ++n;
                ok += good;
              }
      printf("  as it steers, %.0f mm circle, %2.0f %%   %d / %d (tape at most %.0f off the middle)\n", radius, pct, ok, n, worst);
      runs += n;
      fails += n - ok;
    }
  // circles without a start line: none is seen
  for (float radius : {100.0f, 150.0f, 290.0f})
    for (float err : {0.55f, 1.0f, 1.3f}) {
      Road ring;
      for (int a = 0; a < 360; a += 5) {
        const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
        ring.push_back({radius * cosf(p), radius * sinf(p), radius * cosf(q), radius * sinf(q)});
      }
      Sim c; c.mode = road::Mode::CIRCLE; c.speedErr = err; c.x = radius;
      c.run(ring, (int)(2 * (float)M_PI * radius * 2.4f * 1000 / (ROAD_MMPS_PER_PCT * kSpeed * err)));
      ++runs;
      if (c.lost || !c.lines.empty()) { ++fails; printf("  start line seen on a %.0f mm circle without one (%zu) FAILED\n", radius, c.lines.size()); }
    }
  // 4.3 / 4.7: the curves of a road, as ELXIE really steers along it. Arcs (+ = left, degrees) with straights between.
  {
    struct Winding { const char* name; float radius, straight; std::vector<int> arcs; int curves; };
    const Winding roads[] = {{"straight", 200, 1500, {}, 0},
                             {"one 90", 200, 300, {90}, 1},
                             {"gentle 30s: none", 200, 300, {30, -30, 30}, 0},
                             {"left right left, no straights", 200, 0, {90, -90, 90}, 3},
                             {"left right left, 15 cm radius", 150, 0, {80, -80, 80}, 3},
                             {"left right left, 60 degrees", 200, 0, {60, -60, 60}, 3},
                             {"left right left, 70, 15 cm radius", 150, 0, {70, -70, 70}, 3},
                             {"three left, 15 cm straights", 200, 150, {80, 80, 80}, 3},
                             {"three mixed, 30 cm straights", 200, 300, {90, -90, -90}, 3},
                             {"three quarters round, one way", 290, 300, {270}, 1}};
    for (const Winding& w : roads) {
      Road r;
      float x = 0, y = 0, h = (float)M_PI / 2, length = 0;
      auto go = [&](float mm) {
        const float x1 = x + mm * cosf(h), y1 = y + mm * sinf(h);
        r.push_back({x, y, x1, y1});
        x = x1; y = y1; length += mm;
      };
      go(400);
      for (size_t k = 0; k < w.arcs.size(); ++k) {
        if (k && w.straight > 0) go(w.straight);
        const float step = (w.arcs[k] > 0 ? 5 : -5) * (float)M_PI / 180;
        for (int a = 0; a < abs(w.arcs[k]); a += 5) { h += step / 2; go(w.radius * fabsf(step)); h += step / 2; }
      }
      go(400);
      const float all = length;
      go(3000);  // so that the end of the tape is not reached
      const int want = w.curves;
      char name[48];
      snprintf(name, sizeof name, "curves: %s", w.name);
      sweep(name, r, (int)all, [want](const Sim& s) { return !s.lost && !s.pad && s.curves.count() == want; });
    }
  }
  // 4.5 / 4.6: on every circle the speeds its curve allows stay on for 2 laps, the others leave it before one lap
  for (float radius : {100.0f, 120.0f, 180.0f, 220.0f, 290.0f, 380.0f, 420.0f, 600.0f}) {
    Road ring;
    for (int a = 0; a < 360; a += 5) {
      const float p = a * (float)M_PI / 180, q = (a + 5) * (float)M_PI / 180;
      ring.push_back({radius * cosf(p), radius * sinf(p), radius * cosf(q), radius * sinf(q)});
    }
    const road::Curve c = road::curveOf(radius);
    for (uint8_t speed = 1; speed <= 3; ++speed) {
      const float pct = road::curveSpeedPct(c, speed);
      const bool holds = road::curveHolds(c, speed);
      int ok = 0, n = 0;
      for (int dir : {1, -1})
        for (float pitch : {8.0f, 10.0f, 12.0f})
          for (float err : {0.55f, 1.0f, 1.3f})
            for (float weak : {0.9f, 1.0f, 1.1f}) {
              Sim s; s.mode = road::Mode::CIRCLE; s.pitch = pitch; s.speedErr = err; s.rightGain = weak; s.x = radius; s.h = dir * 90;
              if (!holds) s.leave = pct * ROAD_TRACK_MM / (2 * radius) * ROAD_LEAVE_STEER;
              s.run(ring, holds ? (int)(2 * (float)M_PI * radius * 2.5f * 1000 / (ROAD_MMPS_PER_PCT * pct * err)) : 12000, pct);
              const bool good = holds ? !s.lost && !s.pad && s.yaw * dir >= 700 : s.lost && s.ms - ROAD_LEAVE_LOST_MS >= 2000 && s.yaw * dir < 360;
              if (!good && ok == n) printf("    first failure: dir %d pitch %.0f speed x%.2f right x%.2f -> lost %d yaw %.0f after %d ms\n", dir, pitch, err, weak, s.lost, s.yaw, s.ms);
              ++n;
              ok += good;
            }
      printf("  4.5 radius %3.0f mm, %2.0f %%: %-7s %d / %d\n", radius, pct, holds ? "stays" : "leaves", ok, n);
      runs += n;
      fails += n - ok;
    }
  }
  // 15 % on the grid mat, whose corners are 30 cm apart: ELXIE settles between them
  kSpeed = 15;
  sweep("15 %: grid mat, 6 m", mat, 6000, [](const Sim& s) {
    return !s.lost && !s.pad && s.x > -330 && s.x < 920 && s.y > -135 && s.y < 1115 && turns(s, Choice::LEFT) + turns(s, Choice::T_LEFT) == 0;
  });
  // 25 %, as the grid mat needs it: the corners must not end in a U-turn or beside the road
  kSpeed = 25;
  sweep("25 %: corner left", {stem, {0, 500, -3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x < -200 && fabsf(s.y - 500) < 25; });
  sweep("25 %: corner right", {stem, {0, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x > 200 && fabsf(s.y - 500) < 25; });
  sweep("25 %: end of a T", {stem, {-3000, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && fabsf(s.x) > 200 && fabsf(s.y - 500) < 25; });
  sweep("25 %: crossroads", {{0, 0, 0, 5000}, {-800, 500, 800, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.y > 700 && fabsf(s.x) < 25; });
  sweep("25 %: grid mat, 6 m", mat, 6000, [](const Sim& s) {
    return !s.lost && !s.pad && s.x > -330 && s.x < 920 && s.y > -135 && s.y < 1115 && turns(s, Choice::LEFT) + turns(s, Choice::T_LEFT) == 0;
  });
  kSpeed = ROAD_TABLE_SPEED;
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
