// Bat Ears (Adventure 3, src/blocks/bat_ears) on the host: the real module and the real mission
// engine, with fake wheels, front sensor, screen and remote. Checks that what ELXIE does by itself
// is what the missions judge, end to end, up to the saved stars.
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
#include "bat_ears.h"
#include "blocks_config.h"
#include "face.h"
#include "lights.h"
#include "sensor_hub.h"
#include "vm/opcodes_gen.h"
#include "sound.h"
#include "../../src/games/missions/Ports.h"

static unsigned long t = 0;
unsigned long millis() { return t; }
HardwareSerial Serial;
static std::string lastBig, lastSmall;
static int faces = 0, lastFace = -1;
Face face;
void Face::message(const char* b, const char* s) { lastBig = b; lastSmall = s; }
void Face::show(uint8_t e) { faces++; lastFace = e; }
Sound sound;
uint32_t Sound::playEffect(uint8_t) { return 0; }
uint32_t Sound::playMelody(uint8_t) { return 0; }
Lights lights;
void Lights::off() {}
void Lights::setAll(uint32_t) {}
void Lights::effect(uint8_t, uint32_t) {}
SensorHub sensors;
RemoteLink remote;

// Wheels: drive sets the output at once (no ramp), stop is immediate as on the robot.
Motion motion;
static int turns = 0;
void Motion::drive(bool forward, float speed) { outL_ = outR_ = forward ? speed : -speed; mode_ = CONTINUOUS; ++token_; }
void Motion::stop() { outL_ = outR_ = 0; mode_ = IDLE; ++token_; }
uint32_t Motion::driveTimed(bool forward, float speed, float secs) { outL_ = outR_ = forward ? speed : -speed; mode_ = TIMED; endMs_ = t + (uint32_t)(secs * 1000); return ++token_; }
uint32_t Motion::turn(bool, float) { outL_ = -50; outR_ = 50; mode_ = TURN; turns++; return ++token_; }

// One child; progress in RAM.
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
    assert(mission::validObjectives(c.evidence) && c.stars == mission::objectiveStars(c.evidence));
    if (c.stars > best[i]) best[i] = c.stars;
    mission::CommitReply r; r.status = mission::CommitStatus::COMMITTED; r.revision = ++rev; r.bestStars = best[i];
    return r;
  }
};
static Store store;

static SensorState& S() { return const_cast<SensorState&>(sensors.state()); }
static void dist(float cm) { S().distanceCm = cm; }
static void btn(int bit, bool on) { remote.connected_ = true; if (on) remote.buttons_ |= 1u << bit; else remote.buttons_ &= ~(1u << bit); }
static void joy(int8_t x) { remote.connected_ = true; remote.x_ = x; }
static bool left = false;
static void step(int ms) {
  for (int i = 0; i < ms; i += 10) {
    t += 10;
    if (motion.mode_ == Motion::TURN && turns && (t % 500) == 0) { motion.outL_ = motion.outR_ = 0; motion.mode_ = Motion::IDLE; }  // a turn takes ~0.5 s
    if (motion.mode_ == Motion::TIMED && t >= motion.endMs_) { motion.outL_ = motion.outR_ = 0; motion.mode_ = Motion::IDLE; }
    batears::tick(10);
    if (batears::takeLeave()) { left = true; batears::end(); }
  }
}
static bool backing() { return motion.outL_ < 0 && motion.outR_ < 0; }
static void press(int bit) { btn(bit, true); step(30); btn(bit, false); step(30); }
static void tap() { S().touch[0] = true; step(30); S().touch[0] = false; step(30); }
static bool rolling() { return motion.outL_ > 0 && motion.outR_ > 0; }
static bool still() { return motion.outL_ == 0 && motion.outR_ == 0; }
static void openMission(uint8_t id) {
  for (int i = 0; i < id - 1; i++) if (!store.best[i]) store.best[i] = 1;
  left = false;
  remote.buttons_ = 0;
  dist(US_MAX_CM);
  batears::start(id);
  assert(batears::active());
}
// Something in front at `cm` for `ms`, then gone for `gone` ms.
static void show(float cm, int ms = 800, int gone = 1200) { dist(cm); step(ms); dist(US_MAX_CM); step(gone); }

static void peekaboo() {
  openMission(11);
  step(3000);  // invitation, then play: ELXIE waits for a clear front, then rolls
  step(1000);
  assert(rolling());
  dist(15); step(20);
  assert(still() && lastFace == elx::enums::face::SURPRISED);
  step(800);
  assert(still());  // stays while the hand is there
  dist(US_MAX_CM); step(1200);
  assert(rolling() && lastBig == "Peekaboo! 1/3");
  show(12, 3200, 500);  // a long one
  assert(lastBig == "Long peekaboo!");
  step(1000);
  show(5);  // pushed in too close: a safety stop, not counted, and no rolling on by itself
  assert(lastBig == "Too close!" && still());
  step(2000);
  assert(still());
  tap();
  step(1200);
  assert(rolling());
  show(18);
  assert(lastBig == "2 different things?" && still());
  tap();  // yes
  step(200);
  step(4500);
  assert(store.best[10] == 3 && left);
  printf("3.1 Peekaboo: all three stars saved\n");
}

static void peekaboo_waits_and_leaves() {
  store.best[10] = 0;
  openMission(11);
  step(4000);
  assert(rolling());
  step(BAT_ROLL_MAX_MS);
  assert(still() && lastBig == "Anybody there?");
  press(REMOTE_BTN_A);
  step(1000);
  assert(rolling());
  // A + B held: safety stop
  btn(REMOTE_BTN_A, true); btn(REMOTE_BTN_B, true); step(REMOTE_STOP_HOLD_MS + 50);
  btn(REMOTE_BTN_A, false); btn(REMOTE_BTN_B, false); step(30);
  assert(still() && lastBig == "Stopped");
  // B with no stars: leave, nothing saved
  const int before = store.commits;
  press(REMOTE_BTN_B);
  step(50);
  assert(left && store.commits == before && store.best[10] == 0);
  store.best[10] = 2;
}

static void freeze() {
  openMission(12);
  step(16500);  // invitation, Echo Discovery, then green light
  assert(!still());
  int dirs = 0; bool lastFwd = motion.outL_ > 0;
  for (int i = 0; i < 300; i++) { step(10); const bool f = motion.outL_ > 0; if (f != lastFwd) { dirs++; lastFwd = f; } }
  assert(dirs >= 2);  // forward and back
  for (int game = 0; game < 2; game++)
    for (int r = 0; r < 6; r++) {
      step(300);
      if (r == 2) for (int i = 0; i < 300 && !backing(); i++) step(10);
      dist(15); step(20);
      assert(still() && lastBig == "Freeze!");
      step(900);
      assert(still());
      dist(US_MAX_CM); step(1500);
      assert(!still() || (game == 1 && r == 5));  // the last round ends the mission
    }
  step(4500);
  assert(store.best[11] == 3 && left);
  printf("3.2 Freeze!: all three stars saved\n");
}

static void pick(const char* name) {  // the joystick to a command (there are 7 at most)
  for (int i = 0; i < 7 && lastBig != std::string("< ") + name + " >"; i++) { joy(100); step(50); joy(0); step(50); }
  assert(lastBig == std::string("< ") + name + " >");
}

static void teach_stop() {
  openMission(13);
  step(3000);
  assert(lastBig == "< STOP >");
  const char* names[] = {"BACK", "HAPPY", "BEEP", "FACE", "SPIN", "STOP"};
  for (const char* n : names) {
    joy(100); step(50); joy(0); step(50);
    assert(lastBig == std::string("< ") + n + " >");
  }
  // just for fun: BACK rolls back for a second, then waits until the thing has gone
  pick("BACK");
  press(REMOTE_BTN_A);
  step(2600);
  assert(rolling());
  dist(15); step(500);
  assert(backing());
  step(700);
  assert(still() && lastBig == "Just for fun!");
  dist(US_MAX_CM); step(1500);
  assert(rolling() && store.best[12] == 0);
  press(REMOTE_BTN_B); step(50);
  pick("STOP");
  press(REMOTE_BTN_A);
  step(2600);
  assert(rolling());
  dist(15); step(20);
  assert(still());  // IF something in front THEN stop
  step(500);
  dist(US_MAX_CM); step(1500);
  assert(rolling());
  press(REMOTE_BTN_B); step(50);  // STOP again, as a second run
  assert(lastBig == "< STOP >");
  press(REMOTE_BTN_A);
  step(2600);
  show(15, 500, 1500);
  assert(lastBig == "A different thing?");
  tap();
  step(4800);
  assert(store.best[12] == 3 && left);
  printf("3.3 Teach ELXIE to Stop: all three stars saved\n");
}

// ---- 3.4: the scene is the first screen; {good answer, the other one}
static const char* const kScenes[5][3] = {{"A monster!", "BACK", "SPIN"}, {"Rock ahead", "STOP", "BACK"},
                                          {"A friend!", "HAPPY", "BEEP"}, {"Sleepy cat", "STOP", "BEEP"}, {"Clear road", "GO", ""}};
static int scene() {
  for (int i = 0; i < 5; i++) if (lastBig == kScenes[i][0]) return i;
  printf("no scene on the screen: %s / %s\n", lastBig.c_str(), lastSmall.c_str());
  assert(false);
  return -1;
}
// Pick, send and act out; ends just after the result came up.
static void actOut(int sc, const char* name) {
  step(2100);  // the scene, then the picker
  pick(name);
  assert(lastSmall == std::string(kScenes[sc][0]) + " - A: send");
  press(REMOTE_BTN_A);
  step(1000);
  if (sc != 4) dist(15);
  for (int i = 0; i < 700 && lastBig != "Solved!" && lastBig != "Not quite!" && lastBig != "Well done!" && lastBig != "Good idea!" && lastBig != "Saving..."; i++) step(10);
  dist(US_MAX_CM);
  assert(still());
}

static void silly_rules() {
  store.best[13] = 0;
  openMission(14);
  step(2600);
  bool idea = false;
  for (int solved = 0; solved < 3; solved++) {
    const int sc = scene();
    actOut(sc, kScenes[sc][1]);
    if (solved == 2) break;  // the third in a row ends it
    assert(lastBig == "Solved!");
    step(2100);
    if (!idea && sc != 4) {
      assert(lastBig == "Another idea?" && still());
      tap();
      assert(scene() == sc && lastSmall == "another idea?");
      step(2100);
      pick(kScenes[sc][1]);  // the same answer: refused
      press(REMOTE_BTN_A);
      assert(lastBig == "Same idea!");
      actOut(sc, kScenes[sc][2]);
      assert(lastBig == "Good idea!");
      idea = true;
      step(2100);
    }
  }
  step(4800);
  assert(idea && store.best[13] == 3 && left);
  printf("3.4 Silly Rules: all three stars saved\n");
}

// Every scene: a wrong answer, then right; a thing on the clear road only makes ELXIE wait.
static void silly_rules_wrong_answers() {
  store.best[13] = 0;
  openMission(14);
  step(2600);
  for (int k = 0; k < 5; k++) {
    const int sc = scene();
    actOut(sc, "FACE");
    assert(lastBig == "Not quite!");
    step(2100);
    assert(scene() == sc);
    if (sc == 4) {
      step(2100);
      pick("GO");
      press(REMOTE_BTN_A);
      step(1500);
      assert(rolling());
      dist(15); step(20);
      assert(still() && lastBig == "Clear road!");
      step(4000);
      assert(still());
      dist(US_MAX_CM); step(2000);
      assert(rolling());  // the 3 s start again
      step(2500);
      assert(lastBig == "Solved!" || lastBig == "Well done!");
    } else {
      actOut(sc, kScenes[sc][2]);
      assert(lastBig == "Solved!" || lastBig == "Well done!");
    }
    step(2100);
    if (sc != 4) { assert(lastBig == "Another idea?"); press(REMOTE_BTN_B); }
  }
  step(2100);
  press(REMOTE_BTN_B); step(5000);  // leave: the first star is saved
  assert(left && store.best[13] == 1);
  printf("3.4 Silly Rules: wrong answers, a clear road, one star saved\n");
}

static void blocked_move_does_not_count() {
  store.best[13] = 0;
  openMission(14);
  step(2600);
  while (scene() == 4) { actOut(4, "GO"); step(2100); }
  const int sc = scene();
  step(2100);
  pick("SPIN");
  press(REMOTE_BTN_A);
  step(1600);
  motion.guardActive_ = true;  // the cliff guard holds the wheels during the turn
  dist(15); step(600);
  motion.guardActive_ = false;
  assert(still() && lastBig == "Can't spin");  // neither right nor wrong
  dist(US_MAX_CM); step(1500);
  assert(rolling() && lastBig == kScenes[sc][0]);
  press(REMOTE_BTN_B); step(50);
  press(REMOTE_BTN_B); step(100);  // leave with nothing: nothing saved
  assert(left && store.best[13] == 0);
  store.best[13] = 3;
}

static void treasure_guard_and_app_rule() {
  openMission(15);
  step(3000);
  // the app's rule goes in like a picked one (3.5: any action)
  assert(batears::appRule(3));
  step(1600);
  assert(still() && lastBig.rfind("Guard", 0) == 0);
  show(15, 400, 2000);
  assert(lastSmall == "caught 1/3 THEN FACE");
  btn(REMOTE_BTN_A, true); btn(REMOTE_BTN_B, true); step(REMOTE_STOP_HOLD_MS + 50);
  btn(REMOTE_BTN_A, false); btn(REMOTE_BTN_B, false); step(30);
  assert(lastBig == "Stopped");
  tap(); step(1500);  // a new guard: the engine counts from 0 again, and so does the screen
  assert(lastSmall == "on guard THEN FACE");
  for (int i = 0; i < 3; i++) { show(15, 400, 1000); assert(still()); }
  assert(store.best[14] == 0);
  press(REMOTE_BTN_B); step(50);  // a new plan
  pick("SPIN");
  press(REMOTE_BTN_A);
  step(1600);
  for (int i = 0; i < 3; i++) { show(15, 700, 1000); assert(still()); }
  step(60000);
  step(4800);
  assert(store.best[14] == 3 && left);
  assert(!batears::appRule(1));  // no rule mission open any more
  printf("3.5 Treasure Guard: all three stars saved (rule from the app)\n");
}

static void locks_and_app_refusals() {
  // 3.3 takes only STOP from the app; 3.1 takes no rule
  openMission(13);
  step(3000);
  assert(!batears::appRule(2) && !batears::appRule(5) && batears::appRule(1));
  batears::end();
  openMission(11);
  step(3000);
  assert(!batears::appRule(1));
  batears::end();
  // locked: Adventure 2 not finished
  Store saved = store;
  store.best[9] = 0;
  batears::start(11);
  assert(lastBig == "Locked");
  step(3000);
  assert(left);
  store = saved;
}

int main() {
  remote.connected_ = true;
  S().imuOk = false;
  S().touch[0] = false;
  batears::begin(&store, &store);
  peekaboo();
  peekaboo_waits_and_leaves();
  freeze();
  teach_stop();
  silly_rules();
  silly_rules_wrong_answers();
  blocked_move_does_not_count();
  treasure_guard_and_app_rule();
  locks_and_app_refusals();
  printf("bat ears tests passed\n");
  return 0;
}
