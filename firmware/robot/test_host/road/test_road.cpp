// A simulated ELXIE (two wheels, 8 line sensors ahead of the axle) on roads of 20 mm tape.
// Swept over sensor spacing, real speed against the speed guess, and a crooked start.
// It has no wheel slip and no friction: the robot test still decides the ROAD_* values.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "blocks_config.h"
#include "road_follow.h"
#include "road_push.h"

using road::Choice;
static float kSpeed = ROAD_BASE_SPEED;  // % of all missions but 4.5 / 4.6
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

struct Sim {
  float pitch = 10, speedErr = 1;  // sensor spacing (mm); real speed / the guess
  bool gyro = true;
  road::Mode mode = road::Mode::ANY;
  float rightGain = 1;             // the right wheel against the left
  float stall = 35;                // % below which the wheels cannot turn ELXIE on the spot (30 did not)
  float walkStall = 60;            // the same with one wheel only, the other one held by the mat
  bool mat = false;                // it holds the wheels: with both against each other ELXIE does not turn at all
  float x = 0, y = 0, h = 90;      // axle; degrees, 90 = up
  float yaw = 0, outL = 0, outR = 0, lastPos = 0;
  float v = 0, w = 0;              // real speed and turn rate: they lag behind the wheels
  int noLineMs = 0, padMs = 0, ms = 0;
  bool lost = false, pad = false;
  std::vector<Choice> choices;
  road::Follower f;

  bool knownWalk = false;
  std::vector<float> cornerOff;  // after each corner: how far the wheels are off the road (mm)
  bool wasTurning = false;
  float fastest = 0;
  road::Push push;
  void run(const Road& r, int maxMs, float speed = 0, float untilYaw = 1e6f) {
    if (speed == 0) speed = kSpeed;
    const float mmps = ROAD_MMPS_PER_PCT * speed;
    f.start(speed, mmps, mode);
    f.setWalking(knownWalk);
    push.start();
    uint8_t told = 0;
    for (ms = 0; ms < maxMs && !lost && !pad && fabsf(yaw) < untilYaw; ms += 10) {
      const float c = cosf(h * (float)M_PI / 180), s = sinf(h * (float)M_PI / 180);
      road::Input in;
      uint8_t line[8];
      int n = 0;
      for (int i = 0; i < 8; ++i) {
        const float side = (3.5f - i) * pitch;  // + = left
        // 85 over the tape, about 35 a sensor beside it, the table 15
        const float d = tapeDistance(r, x + c * GRID_SENSOR_OFFSET_MM - s * side, y + s * GRID_SENSOR_OFFSET_MM + c * side);
        line[i] = (uint8_t)fminf(85, fmaxf(15, 85 - (d - 4) * 8));
        n += line[i] >= LINE_THRESHOLD;
      }
      const road::View view = road::look(line);
      in.seen = view.seen;
      const bool seen = view.seen;
      in.black = view.black;
      if (seen) lastPos = view.position;
      in.position = seen ? lastPos : (lastPos < 0 ? -100 : lastPos > 0 ? 100 : 0);
      in.yaw = yaw; in.yawOk = gyro; in.outLeft = push.without(outL); in.outRight = push.without(outR); in.dtMs = 10;
      road::Output o = f.update(in);
      if (mat) {  // stuck while driving: more power (road_push.h), by the readings of the ground passing under the bar
        uint16_t raw[8];
        for (int i = 0; i < 8; ++i) raw[i] = (uint16_t)(1500 + line[i] * 12 + 60 * sinf((x + y) / 4 + i) + rand() % 41);
        push.update(raw, f.driving(), 10);
        if (f.driving()) { o.left = push.add(o.left); o.right = push.add(o.right); }
      }
      if (f.choices() != told) { told = f.choices(); choices.push_back(f.lastChoice()); }
      // road_runner's own judgement
      if (f.lost()) lost = true;
      if (wasTurning && !f.turning()) cornerOff.push_back(tapeDistance(r, x, y));
      wasTurning = f.turning();
      fastest = fmaxf(fastest, f.cruise());
      noLineMs = (seen || f.turning()) ? 0 : noLineMs + 10;
      padMs = (n >= ROAD_PAD_SENSORS && !f.turning() && ms >= ROAD_START_MS) ? padMs + 10 : 0;
      if (noLineMs >= (!f.searching() ? ROAD_LOST_MS : f.walking() ? ROAD_WALK_SEARCH_MS : ROAD_CIRCLE_SEARCH_MS)) lost = true;
      if (padMs >= (mode == road::Mode::CIRCLE ? ROAD_NO_ROAD_MS : ROAD_PAD_MM * 1000 / f.mmPerSNow())) pad = true;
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
      // 95 mm track; on the spot the tyres scrub: far slower (about 180 deg/s at 50 %)
      const bool one = mat && f.walking() && (outL == 0) != (outR == 0);  // 50 deg/s at 47 % (robot, 30 Dec 2026)
      const float wTo = mat && spot ? 0 : one ? (fmaxf(fabsf(outL), fabsf(outR)) < walkStall ? 0 : (wr - outL) * k * 0.15f / 95) : spot ? (fabsf(outR) < stall ? 0 : (wr - outL) * k * 0.3f / 95) : (wr - outL) * k / 95;
      v += ((one ? wTo * 47.5f * (outL + outR > 0 ? 1 : -1) * (wTo > 0 ? 1 : -1) : mat && spot ? 0 : (outL + wr) / 2 * k) - v) * 0.2f;  // about 50 ms behind
      w += (wTo - w) * 0.2f;
      h += w * 0.01f * 180 / (float)M_PI;
      yaw += w * 0.01f * 180 / (float)M_PI;
      x += v * 0.01f * cosf(h * (float)M_PI / 180);
      y += v * 0.01f * sinf(h * (float)M_PI / 180);
    }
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
            c.run(ring, (int)(around * (mode == road::Mode::ANY ? 6.0f : 2.5f) * 1000 / (ROAD_MMPS_PER_PCT * kSpeed * err)), kSpeed);
            ++n;
            const bool good = !c.lost && !c.pad && (mode == road::Mode::ANY || c.choices.empty()) && c.yaw * dir >= 700;  // 2 laps, the right way
            if (!good && ok == n - 1) printf("    first failure: dir %d pitch %.0f speed x%.2f right x%.2f -> lost %d pad %d yaw %.0f after %d ms\n", dir, pitch, err, weak, c.lost, c.pad, c.yaw, c.ms);
            ok += good;
          }
    printf("  %s %-30s %d / %d\n", mode == road::Mode::ANY ? "4.1" : "4.2", kRing[shape], ok, n);
    laps += ok;
    rings += n;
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
  // the same at twice the speed, as after a push
  kSpeed = 2 * ROAD_BASE_SPEED;
  sweep("mat speed: grid mat, 6 m", mat, 6000, [](const Sim& s) {
    return !s.lost && !s.pad && s.x > -330 && s.x < 920 && s.y > -135 && s.y < 1115 && turns(s, Choice::LEFT) + turns(s, Choice::T_LEFT) == 0;
  });
  sweep("mat speed: corner left", {stem, {0, 500, -3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x < -200 && fabsf(s.y - 500) < 25; });
  sweep("mat speed: corner right", {stem, {0, 500, 3000, 500}}, 1500, [](const Sim& s) { return !s.lost && !s.pad && s.x > 200 && fabsf(s.y - 500) < 25; });
  sweep("mat speed: curve, 30 cm radius", curve, 1100, [](const Sim& s) { return !s.lost && !s.pad && s.yaw > 60; });
  kSpeed = ROAD_BASE_SPEED;
  // the mat holds the wheels: turns with one wheel at a time
  for (bool known : {false, true}) {  // the surface check found out, or the first corner does
    int ok = 0, n = 0;
    kSpeed = 2 * ROAD_BASE_SPEED;
    for (int dir : {1, -1})
      for (float pitch : {8.0f, 10.0f, 12.0f})
        for (float err : {0.55f, 0.8f, 1.0f})
          for (float x0 : {-6.0f, 0.0f, 6.0f}) {
            Sim m; m.mat = true; m.knownWalk = known; m.pitch = pitch; m.speedErr = err; m.x = x0;
            m.run({{0, -300, 0, 500}, {0, 500, -800.0f * dir, 500}, {-800.0f * dir, 500, -800.0f * dir, -300}, {-800.0f * dir, -300, 0, -300}}, 60000, 0, 350);
            ++n;
            const bool good = !m.lost && !m.pad && m.yaw * dir >= 350;
            if (!good && ok == n - 1) printf("    first failure: dir %d pitch %.0f speed x%.2f x0 %.0f -> x %.0f y %.0f yaw %.0f lost %d stuck %d %d ms\n", dir, pitch, err, x0, m.x, m.y, m.yaw, m.lost, m.f.stuck(), m.ms);
            ok += good;
          }
    printf("  %-34s %d / %d\n", known ? "holding mat, square lap, known" : "holding mat, square lap", ok, n);
    runs += n;
    fails += n - ok;
    kSpeed = ROAD_BASE_SPEED;
  }
  // The grid mat: fast along its straight lines, and after a few corners ELXIE comes out of them on the line.
  {
    int ok = 0, n = 0;
    for (float coast : {0.7f, 1.0f, 1.3f})
      for (int dir : {1, -1})
        for (float pitch : {8.0f, 10.0f, 12.0f}) {
          Sim m; m.pitch = pitch; m.speedErr = coast; m.y = -500;
          const Road big = {{0, -600, 0, 600}, {0, 600, -1200.0f * dir, 600}, {-1200.0f * dir, 600, -1200.0f * dir, -600}, {-1200.0f * dir, -600, 0, -600}};
          m.run(big, 120000, 0, 700);
          ++n;
          float last = 0;
          for (size_t i = m.cornerOff.size() > 3 ? m.cornerOff.size() - 3 : 0; i < m.cornerOff.size(); ++i) last = fmaxf(last, fabsf(m.cornerOff[i]));
          const bool good = !m.lost && !m.pad && m.yaw * dir >= 695 && m.fastest >= 1.8f && last <= 16;  // still under the middle sensors
          if (!good && ok == n - 1) printf("    first failure: speed x%.1f dir %d pitch %.0f -> lost %d yaw %.0f cruise %.1f, last corners off by %.0f mm, learned %.0f\n", coast, dir, pitch, m.lost, m.yaw, m.fastest, last, m.f.learnedMm());
          ok += good;
        }
    printf("  %-34s %d / %d\n", "mat, 2 laps, fast and centred", ok, n);
    runs += n;
    fails += n - ok;
  }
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
  Sim z; z.mat = true; z.walkStall = 200;
  z.run({stem, {0, 500, -3000, 500}}, 20000);
  ++runs;
  if (!z.lost || !z.f.stuck() || z.ms > 9000) { ++fails; printf("  stuck FAILED (%d ms)\n", z.ms); }
  if (fails) { printf("road follow: %d of %d runs FAILED\n", fails, runs); return 1; }
  printf("road follow tests passed (%d runs)\n", runs);
}
