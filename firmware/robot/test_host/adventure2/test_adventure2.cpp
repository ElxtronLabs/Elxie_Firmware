// Adventure 2 rules on the PC. sim() plays a program over the 4 x 4 grid like the robot does
// (grid::Nav from square 14 facing up; a Forward that would leave the mat stops the run).
#include <stdio.h>
#include <string.h>

#include <initializer_list>

#include "adventure2.h"
#include "grid_step.h"

using namespace adv2;
static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); ++g_fail; } } while (0)

static RunReport sim(Session& s, uint8_t stopAfter = 0xFF) {
  RunReport r;
  r.count = s.program(r.steps);
  grid::Nav nav;  // 14, up
  r.path[r.pathLen++] = nav.square;
  for (uint8_t i = 0; i < r.count; ++i) {
    if (i == stopAfter) return r;  // stopped by the child / safety
    if (r.steps[i] == FORWARD) {
      if (!nav.forward()) { r.offMat = true; return r; }
      r.path[r.pathLen++] = nav.square;
    } else if (r.steps[i] == LEFT || r.steps[i] == RIGHT) {
      nav.turn(r.steps[i] == LEFT);
    }
    r.done = (uint8_t)(i + 1);
  }
  return r;
}
static Verdict play(Session& s, std::initializer_list<uint8_t> cards, uint8_t stopAfter = 0xFF) {
  s.clear();
  for (uint8_t c : cards) s.add(c);
  return s.finish(sim(s, stopAfter));
}

int main() {
  Session s;
  // ---- building
  s.begin(0);
  CHECK(s.add(BACK) == NOT_ALLOWED, "Back not on the grid");
  CHECK(s.add(42) == NOT_ALLOWED, "unknown code");
  for (int i = 0; i < 5; ++i) CHECK(s.add(BEEP) == ADDED, "add %d", i);
  CHECK(s.add(SPIN) == FULL, "6th card");
  CHECK(s.oops() && s.count() == 4 && s.oopsUsed(), "oops");
  s.clear();
  CHECK(s.count() == 0 && !s.oops(), "clear");

  // ---- 2.1 Dance Party
  s.begin(0);
  CHECK(!play(s, {SPIN, BEEP}).win, "2 cards: not yet");
  Verdict v = play(s, {SPIN, BEEP, HAPPY});
  CHECK(v.win && v.stars == 1, "3-card dance");
  v = play(s, {SPIN, BEEP, LEFT, RIGHT, HAPPY});
  CHECK(v.win && v.stars == 3 && s.bestStars() == 3, "5-card dance bonus");
  CHECK(!play(s, {SPIN, BEEP, HAPPY}, 1).win, "stopped early");

  // ---- 2.2 Mix It Up
  s.begin(1);
  v = play(s, {BEEP, SPIN, HAPPY});
  CHECK(!v.win, "first dance: not mixed yet");
  v = play(s, {HAPPY, SPIN, BEEP});
  CHECK(!v.win, "mixed but no Oops yet");
  s.clear(); s.add(HAPPY); s.add(SPIN); s.add(SPIN); s.oops(); s.add(BEEP);  // wrong card removed
  v = s.finish(sim(s));
  CHECK(v.win && v.stars == 1, "mixed with Oops: win");
  v = play(s, {SPIN, HAPPY, BEEP});
  CHECK(v.win && v.stars == 1, "same set again: still one dance");
  play(s, {WAIT, BEEP, LIGHTS, HAPPY});
  v = play(s, {HAPPY, LIGHTS, BEEP, WAIT});
  CHECK(v.win && v.stars == 3, "second dance mixed: bonus");

  // ---- 2.3 Find the Cake
  s.begin(2);
  CHECK(!play(s, {FORWARD, FORWARD}).win, "2 squares: not the cake");
  v = play(s, {FORWARD, FORWARD, FORWARD});
  CHECK(v.win && v.stars == 1, "cake");
  v = play(s, {FORWARD, FORWARD, FORWARD, HAPPY});
  CHECK(v.win && v.stars == 3, "cake + Happy");
  v = play(s, {FORWARD, FORWARD, FORWARD, FORWARD});
  CHECK(!v.win && !strcmp(v.small, "off the mat"), "4th Forward leaves the mat");

  // ---- 2.4 Guess Where! (secret programs; cards are not taken)
  s.begin(3);
  CHECK(s.add(FORWARD) == NOT_NOW, "no cards in 2.4");
  uint8_t p[kMaxSteps];
  for (uint8_t k = 0; k < kSecrets; ++k) {  // every secret program stays on the mat
    Session t; t.begin(3);
    uint8_t n = secretProgram(k, p);
    RunReport r; r.count = n; for (uint8_t i = 0; i < n; ++i) r.steps[i] = p[i];
    grid::Nav nav; bool ok = true;
    for (uint8_t i = 0; i < n; ++i) { if (p[i] == FORWARD) ok = ok && nav.forward(); else if (p[i] == LEFT || p[i] == RIGHT) nav.turn(p[i] == LEFT); }
    CHECK(ok, "secret %u stays on the mat", k);
  }
  v = s.finish(sim(s));
  CHECK(v.askGuess && !v.win, "asks the guess");
  v = s.answer(true);
  CHECK(v.win && v.stars == 1, "guessed right");
  v = s.finish(sim(s));
  v = s.answer(false);
  CHECK(v.win && v.stars == 1, "guessed wrong: still played (win)");
  v = s.finish(sim(s));
  v = s.answer(true);
  CHECK(v.win && v.stars == 3, "2 different secrets guessed: bonus");
  CHECK(!s.answer(true).win, "answer without a run: nothing");

  // ---- 2.5 Catch the Star
  s.begin(4);
  v = play(s, {FORWARD, FORWARD, LEFT, FORWARD});
  CHECK(v.win && v.stars == 1, "star by the first route");
  v = play(s, {FORWARD, FORWARD, LEFT, FORWARD});
  CHECK(v.win && v.stars == 1, "same route again: no bonus");
  v = play(s, {LEFT, FORWARD, RIGHT, FORWARD, FORWARD});
  CHECK(v.win && v.stars == 3, "second route: bonus");
  CHECK(!play(s, {FORWARD, FORWARD, RIGHT, FORWARD}).win, "wrong side");

  // ---- 2.6 Dodge the Rock
  s.begin(5);
  v = play(s, {RIGHT, FORWARD, LEFT, FORWARD, FORWARD});
  CHECK(v.win && v.stars == 1, "around the rock to the target");
  v = play(s, {FORWARD, RIGHT, FORWARD, LEFT, FORWARD});
  CHECK(!v.win && !strcmp(v.big, "Bump! Rock!"), "through the rock square");
  CHECK(!play(s, {RIGHT, FORWARD, LEFT, FORWARD}).win, "one short of the target");

  if (g_fail) { printf("adventure2 tests: %d FAILED\n", g_fail); return 1; }
  printf("adventure2 tests OK\n");
  return 0;
}
