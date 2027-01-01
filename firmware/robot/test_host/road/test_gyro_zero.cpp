// The gyro's zero: measured standing still, never from a turn, and again after every stop.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <initializer_list>

#include "gyro_zero.h"

#define CHECK(c) do { if (!(c)) { printf("gyro zero FAILED, line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static GyroZero g;
static float noise() { return (rand() % 101 - 50) / 50.0f * 0.3f; }
// ms of readings, zero + a turn of dps (with a hand's shake); true if there was a new zero.
static bool feed(int ms, float zero, float dps, float shake = 0, bool driving = false) {
  bool any = false;
  for (int t = 0; t < ms; t += 10) {
    const float r[3] = {1.2f + noise(), -0.7f + noise(), zero + dps + shake * sinf(t * 0.02f) + noise()};
    any |= g.update(r, 10, driving);
  }
  return any;
}

int main() {
  for (float zero : {-4.0f, 0.0f, 2.5f}) {
    g = GyroZero();
    for (float dps : {-90.0f, -25.0f, 25.0f, 90.0f}) CHECK(!feed(2000, zero, dps));  // switched on while turning, either way
    CHECK(!feed(2000, zero, 8, 5) && !g.ready());                                   // ... slowly, in a hand
    CHECK(!feed(2000, zero, 0, 0, true) && !g.ready());                             // wheels on
    CHECK(feed(1000, zero, 0) && g.ready() && fabsf(g.zero(2) - zero) < 0.2f);       // standing
    CHECK(!feed(3000, zero, 60) && fabsf(g.zero(2) - zero) < 0.2f);                 // a turn does not spoil it
    CHECK(feed(1000, zero + 1, 0) && fabsf(g.zero(2) - zero - 1) < 0.2f);            // it drifted: measured again
  }
  printf("gyro zero tests passed\n");
}
