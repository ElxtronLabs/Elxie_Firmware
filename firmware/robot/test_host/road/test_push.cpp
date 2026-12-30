// More power when stuck: a simulated ELXIE that moves only above some power, on a table with a little texture.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <initializer_list>

#include "road_push.h"

int main() {
  int fails = 0, runs = 0;
  for (float need : {5.0f, 9.0f, 13.0f, 17.0f, 21.0f, 24.0f, 35.0f, 60.0f})  // % that gets ELXIE moving; 60: more than it may give
    for (float texture : {60.0f, 150.0f, 400.0f})                    // raw, light to dark
      for (int seed = 0; seed < 20; ++seed) {
        srand(seed);
        road::Push p;
        p.start();
        float mm = 0;
        int movedAt = -1;
        for (int ms = 0; ms < 30000; ms += 10) {
          const float out = p.add(10);
          if (out >= need) {
            mm += out * 12 * 0.01f;
            if (movedAt < 0) movedAt = ms;
          }
          uint16_t raw[8];
          for (int i = 0; i < 8; ++i) raw[i] = (uint16_t)(2300 + 40 * i + texture * sinf(mm / (6.0f + i)) + rand() % 81 - 40);
          p.update(raw, true, 10);
        }
        const float got = p.add(10);
        const bool ok = need <= 10 ? p.extra() == 0 : need > 50 ? got == 10 + ROAD_PUSH_LAST_MAX : got >= need && got < need + 2 * ROAD_PUSH_STEP && movedAt < (need > 25 ? 6000 : 3000);
        ++runs;
        if (!ok && fails++ < 5) printf("  needs %.0f %%, texture %.0f: got %.0f %%, moved at %d ms FAILED\n", need, texture, got, movedAt);
      }
  road::Push p;  // full extra, then: never a jump, a stopped wheel stays stopped, without() undoes add()
  uint16_t raw[8] = {};
  for (int ms = 0; ms < 10000; ms += 10) p.update(raw, true, 10);
  float last = 0;
  for (float w = 0; w <= 40; w += 0.5f) {
    const float a = p.add(w);
    ++runs;
    if (a < last || a - last > 0.5f * (1 + ROAD_PUSH_LAST_MAX / 10) + 0.01f || fabsf(p.without(a) - w) > 0.01f) { ++fails; printf("  wheel at %.1f %% FAILED\n", w); }
    last = a;
  }
  ++runs;
  if (p.add(0) != 0 || p.add(-20) != -20) { ++fails; printf("  stopped wheel FAILED\n"); }
  road::Push q;  // pauses and turns do not count as stuck
  for (int ms = 0; ms < 20000; ms += 10) q.update(raw, ms % 1000 < 700, 10);
  ++runs;
  if (q.extra() != 0) { ++fails; printf("  pauses FAILED\n"); }
  // Starting takes 20 %, rolling 12: the extra gets it going, then fades, and it keeps rolling
  for (int seed = 0; seed < 20; ++seed) {
    srand(seed);
    road::Push e;
    e.start();
    bool rolls = false;
    float mm = 0, most = 0;
    int stops = 0;
    for (int ms = 0; ms < 20000; ms += 10) {
      const float out = e.add(10);
      const bool was = rolls;
      rolls = out >= (rolls ? 12 : 20);
      stops += was && !rolls;
      if (rolls) mm += out * 12 * 0.01f;
      most = fmaxf(most, out);
      uint16_t raw[8];
      for (int i = 0; i < 8; ++i) raw[i] = (uint16_t)(2300 + 150 * sinf(mm / (6.0f + i)) + rand() % 81 - 40);
      e.update(raw, true, 10);
    }
    ++runs;
    if (!rolls || e.add(10) > 16 || most > 26 || stops > 1) { ++fails; printf("  easing off FAILED: %.0f %% at the end, most %.0f, stopped %d times\n", e.add(10), most, stops); }
  }
  if (fails) { printf("push: %d of %d runs FAILED\n", fails, runs); return 1; }
  printf("push tests passed (%d runs)\n", runs);
}
