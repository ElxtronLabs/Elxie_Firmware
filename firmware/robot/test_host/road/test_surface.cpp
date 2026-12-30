// The surface check of Adventure 4 on simulated tables: ELXIE turns left and right over a tape, learns the
// table and the tape, and must then read them right with every sensor, whatever calibration was saved.
// Table and tape values are raw readings of a robot (29 Dec 2026).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <initializer_list>

#include "blocks_config.h"
#include "road_surface.h"

using road::SurfaceResult;
typedef const float Raw[8];
static Raw kMatWhite = {1159, 1341, 1695, 1745, 1487, 1755, 819, 855};    // saved calibration, on the grid mat
static Raw kMatBlack = {3309, 3027, 3367, 3323, 3416, 3301, 2662, 2697};
static Raw kWood = {2223, 2339, 2641, 2693, 2617, 2700, 2169, 2197};      // a light wooden table
static Raw kTape = {3600, 3500, 3580, 3560, 3530, 3600, 3440, 3490};

static Raw kMat = {1470, 1565, 1976, 2084, 2064, 2086, 1250, 1290};          // the grid mat, and its printed lines
static Raw kLines = {2401, 2441, 2829, 2841, 2663, 2782, 2627, 2317};

enum Track { STRAIGHT, BEND, CROSSING, START_PAD, NOTHING };
struct Case {
  const char* name;
  Raw* table;
  float shift;    // table darker (+) or lighter (-) than those readings
  float grain;    // +- raw, stripes 14 mm apart
  Track track;
  SurfaceResult want;
  Raw* tape = &kTape;
  float off = 0;  // the tape this far off the middle (mm)
};

static int fails = 0, runs = 0;

struct Table {
  const Case& c;
  float pitch, x0;
  // Sensor i with the bar at heading h (degrees, + = left), pivot at 0,0, the tape along y at x0.
  float raw(int i, float h) const {
    const float r = h * (float)M_PI / 180, side = (3.5f - i) * pitch;
    const float x = -sinf(r) * GRID_SENSOR_OFFSET_MM - cosf(r) * side, y = cosf(r) * GRID_SENSOR_OFFSET_MM - sinf(r) * side;
    float d = 1e6f;
    if (c.track == STRAIGHT || c.track == CROSSING) d = fabsf(x - x0);
    if (c.track == CROSSING) d = fminf(d, fabsf(y - 60));
    if (c.track == BEND) d = fabsf(hypotf(x - x0 + 100, y - 20) - 100);
    if (c.track == START_PAD) d = fmaxf(fabsf(x - x0), fabsf(y - 45)) - 40;
    return mix(i, d, x, y);
  }
  float table(int i, float x, float y) const { return (*c.table)[i] + c.shift + c.grain * sinf((x + 0.3f * y) * 2 * (float)M_PI / 14); }
  float mix(int i, float d, float x, float y) const {
    const float on = fminf(1, fmaxf(0, 1 - (d - 4) / 11));
    return table(i, x, y) + ((*c.tape)[i] - table(i, x, y)) * on;
  }
};

static int pct(float raw, float w, float b) { return (int)fminf(100, fmaxf(0, (raw - w) * 100 / (b - w))); }

static void check(const Case& c) {
  int bad = 0, n = 0, wrongBefore = 0;
  for (float pitch : {8.0f, 10.0f, 12.0f})
    for (float x0 : {-12.0f, 0.0f, 12.0f})
      for (float stall : {35.0f, 65.0f, 85.0f, 200.0f})
        for (float speed : {0.7f, 1.0f, 1.4f}) {
          const Table t{c, pitch, x0 + c.off};
          static road::SurfaceCheck s;
          float h = 0, w = 0, outL = 0, outR = 0, most = 0;
          int ms = 0;
          s.start(0);
          for (; !s.done() && ms < 10000; ms += 10) {
            uint16_t raw[8];
            for (int i = 0; i < 8; ++i) raw[i] = (uint16_t)(t.raw(i, h) + rand() % 31 - 15);
            const road::Output o = s.update(h, raw, 10);
            const float st = MOTOR_RAMP_PER_S * 0.01f;  // as Motion::update
            if (o.right == 0 || o.right * outR < 0) outR = 0;
            outR = o.right > outR ? fminf(o.right, outR + st) : fmaxf(o.right, outR - st);
            const float lt = o.left;
            if (lt == 0 || lt * outL < 0) outL = 0;
            outL = lt > outL ? fminf(lt, outL + st) : fmaxf(lt, outL - st);
            const bool one = s.walking() && (outL == 0) != (outR == 0);  // the mat: only one wheel at a time turns ELXIE
            const float turn = stall > 100 ? (one && fabsf(outR - outL) >= 60 ? (outR - outL) * 1.1f * speed : 0) : fabsf(outR - outL) / 2 < stall * (one ? 0.5f : 1) ? 0 : (outR - outL) * 1.8f * speed;
            w += (turn - w) * 0.2f;
            h += w * 0.01f;
            most = fmaxf(most, fabsf(h));
          }
          uint16_t sw[8], sb[8];
          for (int i = 0; i < 8; ++i) { sw[i] = (uint16_t)kMatWhite[i]; sb[i] = (uint16_t)kMatBlack[i]; }
          road::Surface f{};
          const SurfaceResult r = s.result(sw, sb, &f);
          bool ok = r == c.want && ms < 9000 && most < 60 && fabsf(h) < 15;
          if (r == SurfaceResult::OK)
            for (int i = 0; i < 8; ++i) {
              for (float x = 0; x < 14; x += 1) ok &= pct(t.table(i, x, 0), f.white[i], f.black[i]) <= ROAD_CIRCLE_FLOOR;
              ok &= pct((*c.tape)[i], f.white[i], f.black[i]) >= 58;  // 50 (LINE_THRESHOLD) is black
              wrongBefore += pct(t.table(i, 0, 0), sw[i], sb[i]) >= ROAD_LINE_FLOOR;
            }
          ++n;
          if (!ok && !bad++) printf("    first failure: pitch %.0f x0 %.0f stall %.0f speed %.1f -> result %d, %d ms, heading %.0f (most %.0f), saw %02x\n",
                                    pitch, x0, stall, speed, (int)r, ms, h, most, f.sawTape);
        }
  printf("  %-36s %d / %d%s\n", c.name, n - bad, n, wrongBefore ? "   (saved calibration: table read as road)" : "");
  runs += n;
  fails += bad;
}

int main() {
  const SurfaceResult ok = SurfaceResult::OK;
  const Case cases[] = {
      {"grid mat / white table", &kMatWhite, 0, 20, STRAIGHT, ok},
      {"light wood", &kWood, 0, 60, STRAIGHT, ok},
      {"grid mat, printed lines", &kMat, 0, 20, STRAIGHT, ok, &kLines},
      {"light wood, tape left of the middle", &kWood, 0, 60, STRAIGHT, ok, &kTape, -14},
      {"light wood, tape right of the middle", &kWood, 0, 60, STRAIGHT, ok, &kTape, 14},
      {"light wood, a bend", &kWood, 0, 60, BEND, ok},
      {"light wood, a crossing ahead", &kWood, 0, 60, CROSSING, ok},
      {"light wood, on a start pad", &kWood, 0, 60, START_PAD, SurfaceResult::NO_ROAD},
      {"lighter wood", &kWood, -500, 100, STRAIGHT, ok},
      {"darker wood", &kWood, 200, 50, STRAIGHT, ok},
      {"dark table: refused", &kWood, 800, 30, STRAIGHT, SurfaceResult::NO_ROAD},
      {"no tape: refused", &kWood, 0, 100, NOTHING, SurfaceResult::NO_ROAD},
      {"strong pattern: refused", &kMatWhite, 700, 600, NOTHING, SurfaceResult::UNCLEAR},
  };
  for (const Case& c : cases) check(c);
  // the wheels cannot turn ELXIE: gives up
  static road::SurfaceCheck s;
  s.start(0);
  uint16_t raw[8] = {};
  int ms = 0;
  for (; !s.done() && ms < 10000; ms += 10) s.update(0, raw, 10);
  road::Surface f;
  ++runs;
  if (s.result(raw, raw, &f) != SurfaceResult::NO_TURN || ms > 5000) { ++fails; printf("  stuck FAILED\n"); }
  if (fails) { printf("surface check: %d of %d runs FAILED\n", fails, runs); return 1; }
  printf("surface check tests passed (%d runs)\n", runs);
}
