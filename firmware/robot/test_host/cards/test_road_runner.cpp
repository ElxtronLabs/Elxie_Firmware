// Road Runner (Adventure 4, src/blocks/road_runner) on the host: the real module and the real
// mission engine, with fake wheels, line sensors, gyro, screen and remote. A tiny "road world"
// sets what the line sensors see and how fast ELXIE turns while it follows.
#include <Arduino.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#define private public  // test access to the remote's buttons and the motion job
#include "motion.h"
#include "remote_link.h"
#undef private
#include "blocks_config.h"
#include "face.h"
#include "lights.h"
#include "road_runner.h"
#include "sensor_hub.h"
#include "sound.h"
#include "vm/opcodes_gen.h"
#include "../../src/games/missions/Ports.h"
#include "../../src/games/missions/adventure4/Adventure4Config.h"

static unsigned long t = 0;
unsigned long millis() { return t; }
HardwareSerial Serial;
static std::string lastBig, lastSmall;
static int lastFace = -1;
Face face;
void Face::message(const char* b, const char* s) { lastBig = b; lastSmall = s; }
void Face::show(uint8_t e) { lastFace = e; }
Sound sound;
uint32_t Sound::playEffect(uint8_t) { return 0; }
uint32_t Sound::playMelody(uint8_t) { return 0; }
Lights lights;
void Lights::off() {}
void Lights::setAll(uint32_t) {}
void Lights::effect(uint8_t, uint32_t) {}
SensorHub sensors;
static SensorState& S() { return const_cast<SensorState&>(sensors.state()); }
RemoteLink remote;

Motion motion;
static float followPct = 0;
uint32_t Motion::followLine(float speed, float, float) { followPct = speed; outL_ = outR_ = speed; mode_ = FOLLOW; return ++token_; }
static road::Mode followMode = road::Mode::ANY;
uint32_t Motion::followRoad(float speed, float, float mmPerS, road::Mode mode) { assert(mmPerS > 0); followMode = mode; road_.start(speed, mmPerS, mode); return followLine(speed, 0); }
uint32_t Motion::surfaceCheck() { surface_.start(S().yaw); mode_ = SURFACE; return ++token_; }
namespace gridcmd { bool stepParams(float*, float*, uint8_t* pct) { *pct = GRID_SPEED_DEFAULT; return false; } }  // speed not calibrated
void Motion::stop() { outL_ = outR_ = 0; mode_ = IDLE; ++token_; }

struct Store : mission::ProfilePort, mission::ProgressPort {
  uint8_t best[mission::MISSION_COUNT] = {};
  uint32_t rev = 0, next = 0;
  int commits = 0;
  mission::ProfileInfo active() override { mission::ProfileInfo p; p.valid = true; p.robotId = 1; p.generation = 1; p.profileId = 5; return p; }
  uint32_t allocateAttemptId() override { return ++next; }
  bool read(uint32_t, uint32_t, mission::ProgressView& v) override { v.revision = rev; for (int i = 0; i < mission::MISSION_COUNT; i++) v.bestStars[i] = best[i]; return true; }
  mission::CommitReply commit(const mission::Candidate& c) override {
    commits++;
    const int i = (int)c.key.missionId - 1;
    if (c.stars > best[i]) best[i] = c.stars;
    mission::CommitReply r; r.status = mission::CommitStatus::COMMITTED; r.revision = ++rev; r.bestStars = best[i];
    return r;
  }
};
static Store store;

// ---- the road world
static float rate = 0;  // deg/s while following
static void see(int n) {  // n sensors on black in the middle (0 = no line, 8 = pad)
  for (int i = 0; i < 8; ++i) S().line[i] = 0;
  for (int i = 0; i < n; ++i) S().line[(8 - n) / 2 + i] = 100;
  S().lineSeen = n > 0;
  S().linePosition = 0;
}
static void online() { see(2); }
static bool following() { return motion.mode_ == Motion::FOLLOW && motion.outL_ > 0; }
static bool left = false;
static bool tape = true, turns = true;  // for the surface check: a tape under ELXIE; the wheels turn it
static void sweep() {  // one tick of the surface check, on a light wooden table
  uint16_t raw[8];
  for (int i = 0; i < 8; ++i) raw[i] = tape && fabsf((i - 3.5f) * 10 - S().yaw * 0.8f) < 9 ? 3500 : 2400;
  const road::Output o = motion.surface_.update(S().yaw, raw, 10);
  motion.outL_ = o.left;
  motion.outR_ = o.right;
  if (turns) S().yaw += (o.right - o.left) * 0.018f;
  if (motion.surface_.done()) motion.stop();
}
static void step(int ms) {
  for (int i = 0; i < ms; i += 10) {
    t += 10;
    const bool f = following();
    S().gyroZ = f ? rate : 0;
    if (f) S().yaw += rate * 0.01f;
    if (motion.mode_ == Motion::SURFACE) sweep();
    roadrun::tick(10);
    if (roadrun::takeLeave()) { left = true; roadrun::end(); }
  }
}
static void btn(int bit, bool on) { remote.connected_ = true; if (on) remote.buttons_ |= 1u << bit; else remote.buttons_ &= ~(1u << bit); }
static void press(int bit) { btn(bit, true); step(30); btn(bit, false); step(30); }
static void joy(int8_t x) { remote.connected_ = true; remote.x_ = x; step(50); remote.x_ = 0; step(50); }
static void tap() { S().touch[0] = true; step(30); S().touch[0] = false; step(30); }
static void openMission(uint8_t id) {
  for (int i = 0; i < id - 1; i++) if (!store.best[i]) store.best[i] = 1;
  left = false;
  remote.buttons_ = 0;
  S().distanceCm = US_MAX_CM;
  rate = 0;
  online();
  roadrun::start(id);
  assert(roadrun::active());
  step(3000);  // the invitation, then Ready
}
static void afterRun() { online(); rate = 0; step(2500); }  // put back on the road, the run's screen ends

static void follow_the_line() {
  openMission(16);
  assert(lastBig == "Pat to go");
  tap();
  assert(following() && followPct == ROAD_TABLE_SPEED);  // half of Adventure 2's speed
  step(1500);
  see(8);  // a corner or a T is no finish pad, however slowly ELXIE crosses it
  step(500);
  online();
  assert(following());
  step(15200);
  assert(lastBig == "15 s! Now lift me");
  see(0);  // lifted off the line
  step(350);
  assert(!following() && lastFace == elx::enums::face::DIZZY);
  step(50);
  assert(lastBig == "Well done!");  // followed the set time, and "I'm lost" when lifted: *
  afterRun();
  assert(lastBig == "Pat to go");
  tap();
  step(15200);  // a second good run: "a different spot?"
  assert(lastBig == "A different spot?" && !following());
  tap();
  step(4500);
  assert(store.best[15] == 2 && left);
  printf("4.1 Follow the Line: ** saved\n");
}

static void hand(int ms) { S().distanceCm = 5; step(20); assert(!following()); step(ms); S().distanceCm = US_MAX_CM; }

static void roadblock() {
  store.best[15] = 0;
  openMission(16);
  tap();
  step(15200);
  see(0); step(400);  // "I'm lost!": the first star
  afterRun();
  tap();
  step(3000);
  hand(0);
  assert(lastBig == "Roadblock!");
  S().distanceCm = 5;
  tap();
  assert(!following());  // the hand is still there
  S().distanceCm = US_MAX_CM;
  step(1000);
  assert(!following());  // never by itself
  tap();
  assert(following());
  step(5200);
  assert(following() && lastBig == "Well done!" && lastSmall == "2 of 3 stars! Go on");
  press(REMOTE_BTN_B);
  step(2500);
  press(REMOTE_BTN_B);
  step(4500);
  assert(store.best[15] == 2 && left);
  printf("4.1 Roadblock: second star saved\n");
}

static void lifted_reads_black() {  // lifted, the sensors may see "black" instead of nothing
  openMission(16);
  tap();
  assert(followMode == road::Mode::ANY);
  step(3000);
  see(8);
  step(1100);
  assert(!following() && lastBig == "I'm lost!");
  afterRun();
  press(REMOTE_BTN_B);
  step(100);
  assert(left);
  printf("4.1 lifted with all sensors black: lost\n");
}

static void round_and_round() {
  openMission(17);
  tap();
  assert(following() && followMode == road::Mode::CIRCLE && followPct == ROAD_TABLE_SPEED);  // the same base speed, no corners
  rate = 45;  // 8 s a lap
  step(8200);
  assert(lastBig == "Well done!");
  press(REMOTE_BTN_B);
  afterRun();
  tap();
  rate = -45;  // turned around
  step(8200);
  assert(following() && lastSmall == "2 of 3 stars! Go on");
  step(16200);
  step(4500);
  assert(store.best[16] == 3 && left);
  printf("4.2 Round and Round: *** saved (both ways, 3 laps)\n");
}

static void start_line() {  // seen by the sensors: a short strip of black counts, being lifted does not
  store.best[16] = 0;
  openMission(17);
  tap();
  rate = 45;
  step(500);
  see(8); step(150); online();    // over the line: the lap starts here, 22 degrees in
  step(7600);
  assert(lastBig != "Lap 1!" && lastBig != "Well done!");  // turned 360 degrees, not at the line yet
  step(300);
  see(8); step(150); online(); step(50);
  assert(lastBig == "Well done!");  // over it again: one lap
  press(REMOTE_BTN_B); afterRun();
  tap();
  rate = 45;
  step(7000);  // 315 degrees, then lifted with all sensors black
  const std::string before = lastBig;
  see(8); step(900); online();
  assert(following() && lastBig.find("Lap") == std::string::npos);
  press(REMOTE_BTN_B); afterRun();
  press(REMOTE_BTN_B); step(5000);
  assert(left);
  rate = 0;
  printf("4.2 start line: laps count at the line\n");
}

// The start line crossed at a slant: a strip 3 sensors wide goes over the bar from left to right, never under most of it.
static void slanted_line() {
  for (int at = -2; at <= 8; ++at) {
    for (int i = 0; i < 8; ++i) S().line[i] = (i == 3 || i == 4 || (i >= at && i < at + 3)) ? 100 : 0;
    step(60);
  }
  online(); step(60);
}
static void start_line_at_a_slant() {
  const Store saved = store;
  store.best[16] = 0;
  openMission(17);
  tap();
  rate = 45;
  step(500);
  slanted_line();
  step(6900);
  assert(lastBig != "Well done!");  // not there yet
  slanted_line();
  assert(lastBig == "Well done!");  // one lap
  press(REMOTE_BTN_B); afterRun();
  press(REMOTE_BTN_B); step(5000);
  assert(left);
  // 4.5: the learning lap is measured from the line to the line, and ends there
  S().imuOk = S().gyroReady = true; S().accelZ = 1; S().yaw = 0;
  openMission(20);
  tap(); step(2000);
  assert(following());
  rate = 45;
  slanted_line();
  const float from = S().yaw;
  step(7200);
  assert(following());
  slanted_line();
  assert(!following() && fabsf(S().yaw - from - 360) < 15 && lastSmall == "pat: yes, < >: change");
  afterRun(); step(1000);
  press(REMOTE_BTN_B); step(5000);
  assert(left);
  S().imuOk = false;
  rate = 0;
  store = saved;
  printf("4.2 and 4.5 start line at a slant: seen\n");
}

// 4.5 learning lap: put down just past the line it ends on the line, and never while ELXIE is still over it.
static void learning_ends_at_the_line() {
  const Store saved = store;
  for (int dir : {1, -1}) {
    S().imuOk = true; S().gyroReady = false; S().accelZ = 1; S().yaw = 0;
    openMission(20);
    tap(); step(2000);
    assert(!following() && motion.mode_ == Motion::IDLE);  // no sweep before the gyro's zero is known
    S().gyroReady = true;
    tap(); step(2000);
    assert(following());
    const float from = S().yaw;
    rate = 45 * dir;
    step(7200);  // 324 degrees: the line for the first time
    assert(following());
    slanted_line(); step(50);
    assert(!following() && lastSmall == "pat: yes, < >: change" && fabsf(S().yaw - from) < 360);
    afterRun(); step(1000);
    press(REMOTE_BTN_B); step(5000);
    // the line first seen after an eighth, then crossed slowly from 375 degrees on: it still ends behind the line
    openMission(20);
    S().yaw = 0;
    tap(); step(2000);
    rate = 45 * dir;
    step(600);
    slanted_line();
    const float line = S().yaw;
    step(7700);
    see(8); step(700);
    assert(following() && fabsf(S().yaw - line) > mission::cfg::ROAD_LINE_MISS_DEG - 15);
    online(); step(100);
    assert(!following() && lastSmall == "pat: yes, < >: change");
    afterRun(); step(1000);
    press(REMOTE_BTN_B); step(5000);
  }
  S().imuOk = false;
  rate = 0;
  store = saved;
  printf("4.5 learning lap: ends at the line\n");
}

// Too fast and off the circle for a moment: it has left, whatever the sensors see next.
static void left_means_left() {
  const Store saved = store;
  openMission(20);
  joy(-100);  // Fast, on a circle that does not hold it
  tap();
  rate = 60;
  step(3000);
  see(0); step(150);
  const bool stopped = !following();
  see(2); step(300);
  assert(stopped && !following() && lastBig == "Too fast!");
  afterRun();
  press(REMOTE_BTN_B); step(5000);
  rate = 0;
  store = saved;
  printf("4.5 too fast: other tape is not the road\n");
}

static void too_fast_with_the_speed_picker() {
  openMission(20);
  assert(lastBig == "< Slow >");
  joy(-100);  // Slow -> Fast
  assert(lastBig == "< Fast >");
  tap();
  assert(followPct == ROAD_SPEED_FAST);
  rate = 60;
  step(3000);
  see(0);
  step(400);
  step(50);
  assert(lastBig == "Too fast!");
  afterRun();
  joy(100);  // Fast -> Slow
  assert(lastBig == "< Slow >");
  tap();
  rate = 40;
  step(9300);  // a lap at Slow after Fast failed: *
  see(0); step(400); afterRun();
  joy(100);  // Medium
  assert(lastBig == "< Medium >");
  tap();
  assert(followPct == ROAD_SPEED_MEDIUM);
  rate = 50;
  step(7400);  // Medium laps, Fast failed: the fastest that works **
  assert(following() && lastSmall == "2 of 3 stars! Go on" && store.best[19] == 0);  // the bonus does not end it
  press(REMOTE_BTN_B); afterRun();
  joy(100);  // Fast again, now after slower laps: the second star
  assert(lastBig == "< Fast >");
  tap();
  rate = 60;
  step(3000);
  see(0); step(400);
  step(5000);
  assert(store.best[19] == 3 && left);
  printf("4.5 Too Fast!: *** saved (Fast first, Medium laps, Fast again)\n");
}

// 4.5 / 4.6 with a gyro: one lap at Slow measures the circle, then the speeds fit it. It is no run for the mission.
static void learn(float radiusMm, const char* name, bool good = true) {
  S().yaw = 0;
  tap(); step(2000);
  assert(following() && followPct == ROAD_SPEED_SLOW && followMode == road::Mode::CIRCLE);
  rate = ROAD_MMPS_PER_PCT * ROAD_SPEED_SLOW / radiusMm * 180 / (float)M_PI;
  for (int i = 0; i < 600 && following(); ++i) step(100);
  const std::string found = std::string(strcmp(name, "Too easy!") ? name : "Easy curve") + "?";
  assert(!following() && lastBig == found && lastSmall == "pat: yes, < >: change");
  afterRun();
  assert(!following() && lastBig == found);  // waits for an answer
  tap();
  assert(!following() && lastBig == name);
  step(strcmp(name, "Too easy!") ? 1600 : 4100);
  assert(!following() && (good ? lastBig == "< Slow >" : lastSmall == "I learn the circle"));  // never drives on by itself
}
static void learns_the_circle() {
  const Store saved = store;
  S().imuOk = S().gyroReady = true;
  S().accelZ = 1;
  openMission(20);
  assert(lastBig == "Pat to go" && lastSmall == "I learn the circle");
  S().yaw = 0;
  tap(); step(4000);
  press(REMOTE_BTN_B); step(2500);  // stopped half way: learns again
  assert(lastSmall == "I learn the circle");
  learn(290, "Medium curve");
  assert(store.commits == saved.commits);
  struct { int8_t x; float pct; bool leaves; } medium[] = {{0, ROAD_SPEED_SLOW, false}, {100, ROAD_SPEED_MEDIUM, false}, {100, ROAD_SPEED_FAST, true}};
  for (auto& m : medium) {
    if (m.x) joy(m.x);
    S().yaw = 0;
    tap(); step(2000);
    assert(following() && followPct == m.pct && motion.road_.leaving_ == m.leaves);
    press(REMOTE_BTN_B); step(2500);
  }
  joy(100);  // back to Slow
  remote.y_ = 100; step(50); remote.y_ = 0; step(2000);  // another circle
  assert(lastSmall == "I learn the circle");
  learn(150, "Tight curve");
  remote.y_ = 100; step(50); remote.y_ = 0; step(2000);
  learn(500, "Too easy!", false);  // every speed would stay on: asks for another circle, no speed to pick
  joy(100);
  assert(lastSmall == "I learn the circle");
  learn(290, "Medium curve");      // the smaller circle is learned by the next pat
  // the start line measures the speed: 0.235 s over the tape = 100 mm/s, not the guessed 144
  remote.y_ = 100; step(50); remote.y_ = 0; step(2000);
  S().yaw = 0;
  tap(); step(2000);
  rate = 100.0f / 290 * 180 / (float)M_PI;
  see(8); step(240); online();
  for (int i = 0; i < 600 && following(); ++i) step(100);
  assert(lastBig == "Medium curve?");  // 418 mm = easy by the guess
  afterRun(); step(60000);
  assert(lastBig == "Medium curve?");  // no hint over the question
  // read wrongly: the joystick puts it right, both ways round, and the speeds follow
  joy(100); assert(lastBig == "Easy curve?");
  joy(100); assert(lastBig == "Tight curve?");
  joy(-100); assert(lastBig == "Easy curve?");
  tap(); assert(lastBig == "Too easy!");
  step(5000);
  learn(500, "Too easy!", false);
  S().yaw = 0;
  tap(); step(2000);
  rate = ROAD_MMPS_PER_PCT * ROAD_SPEED_SLOW / 500 * 180 / (float)M_PI;
  for (int i = 0; i < 600 && following(); ++i) step(100);
  assert(lastBig == "Easy curve?");
  afterRun();
  joy(-100); assert(lastBig == "Medium curve?");
  joy(-100); assert(lastBig == "Tight curve?");
  tap(); step(2000);
  assert(lastBig == "< Slow >");
  joy(100);
  S().yaw = 0;
  tap(); step(2000);
  assert(following() && followPct == ROAD_SPEED_MEDIUM && motion.road_.leaving_);  // tight: Medium leaves it
  press(REMOTE_BTN_B); step(2500);
  press(REMOTE_BTN_B); step(5000);
  assert(left);
  S().imuOk = false;
  store = saved;
  printf("4.5 learning lap: tight, medium and easy circles\n");
}

static void road_repair() {
  store.best[18] = 0;  // 4.5 above needed 4.4 open: start this one fresh
  openMission(19);
  tap();
  step(3000);
  see(0);  // the gap in the road
  step(400);
  step(50);
  assert(lastBig == "I'm lost!" && lastSmall == "now fix the road");
  afterRun();
  tap();
  step(4000);
  see(8);  // a tape across the road: not the pad
  step(150);
  online();
  step(500);
  assert(following());
  assert(followMode == road::Mode::ANY);
  see(8);  // the finish pad
  step(600);  // 6 cm of black at the base speed
  assert(!following());
  step(4000);
  assert(store.best[18] == 0 && !left);  // * earned, the attempt goes on for the bonus
  press(REMOTE_BTN_B);  // leave with *: saved
  step(4500);
  assert(store.best[18] == 1 && left);
  printf("4.4 Road Repair: * saved on leaving\n");
}

static void my_road_trip_with_three_curves() {
  openMission(22);
  tap();
  for (int c = 0; c < 3; c++) {
    rate = 0; step(1000);   // straight
    rate = 45; step(2000);  // a 90 degree curve
  }
  rate = 0; step(1000);
  see(8);  // the finish pad
  step(600);  // 6 cm of black at the base speed
  step(6500);
  assert(store.best[21] == 0 && !left);  // ** earned, the attempt goes on for the toll gate
  press(REMOTE_BTN_B);  // leave with **: saved
  step(6500);
  assert(store.best[21] == 2 && left);
  printf("4.7 My Road Trip: ** saved on leaving (3 curves), the Licence\n");
}

static void winding_road() {  // curves with short straights, and curves that follow each other directly
  for (int straight : {400, 0}) {
    store.best[21] = 0;
    openMission(22);
    tap();
    step(1000);
    for (int c = 0; c < 3; c++) {
      rate = c % 2 && !straight ? -45 : 45; step(2000);
      rate = 0; step(straight);
    }
    step(1000);
    see(8); step(600); step(6500);
    assert(!left);  // ** earned: B saves and leaves
    press(REMOTE_BTN_B); step(6500);
    assert(left && store.best[21] == 2);
  }
  printf("4.7 My Road Trip: ** saved (3 curves without long straights)\n");
}

static void toll_gate() {
  store.best[21] = 0;
  openMission(22);
  tap();
  rate = 0; step(1000);
  rate = 45; step(2000);
  rate = 0; step(1000);
  hand(500);
  assert(lastBig == "Toll gate!");
  step(2500);
  assert(!following() && lastBig == "Pat to pay");
  tap();
  assert(following());
  for (int c = 0; c < 2; c++) {
    rate = 0; step(1000);
    rate = -45; step(2000);
  }
  rate = 0; step(1000);
  see(8);
  step(600);  // 6 cm of black at the base speed
  step(6500);
  assert(store.best[21] == 3 && left);
  printf("4.7 My Road Trip: *** saved (toll gate, 1 + 2 curves)\n");
}

// B leaves every mission, in Ready and right after a run: the stars so far are saved, without any it just exits.
static void b_leaves_every_mission() {
  const Store saved = store;
  for (uint8_t id = 16; id <= 22; ++id) {
    for (bool ready : {false, true}) {
      store.best[id - 1] = 0;
      openMission(id);  // no star: a short run, stopped
      tap(); step(1000);
      int commits = store.commits;
      press(REMOTE_BTN_B);
      assert(!following() && !left);  // the first B only stops the run
      if (ready) afterRun();
      press(REMOTE_BTN_B); step(100);
      assert(left && store.commits == commits && store.best[id - 1] == 0);

      openMission(id);  // the first star
      const bool speeds = id == 20 || id == 21;
      if (speeds) joy(-100);  // Fast
      tap();
      if (id == 16) { step(15200); see(0); step(400); }
      if (id == 17) { rate = 45; step(8200); press(REMOTE_BTN_B); }
      if (id == 19 || speeds) {  // lost first
        step(3000); see(0); step(450); afterRun();
        if (speeds) joy(100);  // Slow
        tap();
      }
      if (speeds) { rate = 40; step(9300); press(REMOTE_BTN_B); }
      if (id == 18 || id == 19 || id == 22) { step(4000); see(8); step(650); }
      assert(!following() && !left && store.best[id - 1] == 0);
      if (ready) afterRun();
      commits = store.commits;
      press(REMOTE_BTN_B); step(6500);
      assert(left && store.commits == commits + 1 && store.best[id - 1] == 1);
    }
  }
  store = saved;
  online(); rate = 0;
  printf("B leaves 4.1-4.7: stars saved, or just out\n");
}

static void safety_and_ready() {
  store.best[17] = 0;
  openMission(18);
  see(0);
  step(100);
  assert(lastBig == "Put me on");
  tap();
  assert(!following() && lastBig == "I can't see");  // no run without a road
  online();
  step(1600);
  tap();
  assert(following());
  S().distanceCm = 5;  // something in front
  step(20);
  assert(!following() && lastBig == "Too close!");
  S().distanceCm = US_MAX_CM;
  step(5000);
  assert(!following());  // never resumes by itself
  tap();
  assert(following());
  btn(REMOTE_BTN_A, true); btn(REMOTE_BTN_B, true); step(REMOTE_STOP_HOLD_MS + 50);
  btn(REMOTE_BTN_A, false); btn(REMOTE_BTN_B, false); step(30);
  assert(!following());
  step(2500);
  tap();
  assert(following());
  remote.connected_ = false;
  step(20);
  assert(!following() && lastSmall == "Remote disconnected");
  step(2500);
  btn(REMOTE_BTN_A, true); step(50);
  assert(!following());  // reconnecting with a held button is not a new start
  btn(REMOTE_BTN_A, false); step(50);
  tap();
  assert(following());
  motion.guardActive_ = true;
  step(20);
  assert(!following() && lastSmall == "Edge detected");
  motion.guardActive_ = false;
  step(2500);
  assert(!following());
  tap();
  assert(following());
  press(REMOTE_BTN_B);  // B in a run: stop
  assert(!following() && lastBig == "Stopped");
  step(2500);
  const int before = store.commits;
  press(REMOTE_BTN_B);  // B in Ready, nothing won: leave, nothing saved
  step(100);
  assert(left && store.commits == before && store.best[17] == 0);
  store.best[17] = 2;
  // locked without Adventure 3
  Store saved = store;
  store.best[14] = 0;
  left = false;
  roadrun::start(16);
  assert(lastBig == "Locked");
  step(3000);
  assert(left);
  store = saved;
}

// With the gyro there, every mission looks at the surface first: ELXIE drives only after it.
static bool checking() { return motion.mode_ == Motion::SURFACE; }
static void surface_check() {
  const Store saved = store;
  S().imuOk = S().gyroReady = true;
  S().accelZ = 1;
  const IrCalibration cal = sensors.calibration();
  for (uint8_t id = 16; id <= 22; ++id) {
    S().yaw = 0;
    openMission(id);
    for (int i = 0; i < 8; ++i) S().line[i] = 60;  // the saved calibration sees road everywhere
    tap();
    assert(checking() && !following() && !sensors.surfaceKnown() && lastBig == "Sniff sniff...");
    online();
    step(3000);
    assert(following() && sensors.surfaceKnown());
    assert(sensors.surfaceWhite(3) < 2700 && sensors.surfaceBlack(3) > 3300);
    press(REMOTE_BTN_B);
    step(2500);
    S().yaw = 0;
    tap();
    assert(checking());  // a new run may be on another table: look again
    press(REMOTE_BTN_B);
    assert(!checking() && !following() && lastBig == "Stopped" && !sensors.surfaceKnown());
    step(3000);
    assert(!checking() && !following());  // never by itself
    press(REMOTE_BTN_B);
    step(5000);
    assert(left && !sensors.surfaceKnown());  // the next mission starts from the saved calibration
  }
  for (int i = 0; i < 16; ++i) assert(cal.white[i] == sensors.calibration().white[i] && cal.black[i] == sensors.calibration().black[i]);
  // what stops it
  openMission(18);
  S().yaw = 0; tape = false;
  tap(); step(3000);
  assert(!following() && !checking() && lastBig == "I can't see");
  tape = true; turns = false;
  tap(); step(2000);
  assert(!following() && !checking() && lastBig == "I can't turn");
  turns = true;
  S().yaw = 0;
  tap(); assert(checking());
  S().distanceCm = 5; step(20);
  assert(!checking() && motion.outL_ == 0 && lastBig == "Too close!");
  tap(); assert(!checking());  // the hand is still there
  S().distanceCm = US_MAX_CM; step(3000);
  tap(); assert(checking());
  motion.guardActive_ = true; step(20); motion.guardActive_ = false;
  assert(!checking() && lastSmall == "Edge detected");
  tap(); assert(checking());
  remote.connected_ = false; step(20);
  assert(!checking() && lastSmall == "Remote disconnected");
  tap(); assert(checking());
  S().pitch = 80; step(LIFT_STOP_MS + 50); S().pitch = 0;
  assert(!checking() && lastBig == "Put me down");
  btn(REMOTE_BTN_A, false); step(3000);
  press(REMOTE_BTN_B); step(3000);
  assert(left);
  // a toll gate on the way: the pat goes on at once, on the same road
  openMission(22);
  S().yaw = 0;
  tap(); step(3000);
  assert(following());
  step(2500);
  hand(500);
  assert(lastBig == "Toll gate!");
  step(2500);
  tap();
  assert(following() && !checking());
  press(REMOTE_BTN_B); step(2500);
  press(REMOTE_BTN_B); step(5000);
  S().imuOk = false;
  store = saved;
  printf("surface check: before a run in all of 4.1-4.7, stops, saved calibration untouched\n");
}

int main() {
  remote.connected_ = true;
  S().imuOk = false;
  S().touch[0] = false;
  roadrun::begin(&store, &store);
  follow_the_line();
  roadblock();
  lifted_reads_black();
  round_and_round();
  start_line();
  start_line_at_a_slant();
  learning_ends_at_the_line();
  left_means_left();
  too_fast_with_the_speed_picker();
  learns_the_circle();
  road_repair();
  my_road_trip_with_three_curves();
  winding_road();
  toll_gate();
  safety_and_ready();
  b_leaves_every_mission();
  surface_check();
  printf("road runner tests passed\n");
  return 0;
}
