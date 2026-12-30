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
static bool appUp = false;
static void link(bool up) { appUp = up; batears::setAppLink(up); }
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
  if (id >= 13 && !appUp) step(BAT_NO_APP_MS);  // 3.3-3.5 first say that no app is there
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

static void treasure_guard() {
  openMission(15);
  step(3000);
  pick("FACE");
  press(REMOTE_BTN_A);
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
  printf("3.5 Treasure Guard: all three stars saved\n");
}

// ---- 3.3-3.5 in the app: what RobotApi does, a state taken after every step
using mission::RuleInput; using mission::RuleMissionView; using mission::RuleNote; using mission::RulePhase; using mission::RulePlayer; using mission::RuleWait; using mission::RuleAction;
static RuleMissionView app;           // the last state told
static int told = 0;
static uint32_t notes = 0;            // bit per RuleNote heard
static void poll() {
  RuleMissionView v;
  if (!batears::takeAppState(v)) return;
  assert(v.attemptId != app.attemptId || v.seq == (uint16_t)(app.seq + 1));  // none lost, none twice
  app = v; told++;
  notes |= 1u << (int)v.note;
}
static void run(int ms) { for (int i = 0; i < ms; i += 10) { step(10); poll(); } }
static bool heard(RuleNote n) { const bool h = notes >> (int)n & 1; notes = 0; return h; }
static bool rule(RuleAction a) { const bool ok = batears::appRule(app.attemptId, (uint8_t)a); poll(); return ok; }
static bool input(RuleInput i) { const bool ok = batears::appInput(app.attemptId, i); poll(); return ok; }
static void openForApp(uint8_t id) {
  link(true);
  openMission(id);
  poll();
  assert(app.phase == RulePhase::INVITING && app.player == RulePlayer::NONE && app.seq == 1);
  assert(!rule(RuleAction::STOP) && !input(RuleInput::LEAVE));  // not joined
  assert(!batears::appJoin(app.attemptId + 1));
  run(3000);
  assert(lastBig == "Look at the app" && app.phase == RulePhase::INVITING);
  assert(batears::appJoin(app.attemptId) && batears::appJoin(app.attemptId));
  run(2600);
  assert(app.phase == RulePhase::PICKING && app.player == RulePlayer::APP && still());
}

static void app_plays_teach_stop() {
  store.best[12] = 0;
  openForApp(13);
  run(30000);  // the child reads the instructions: ELXIE stands still
  assert(app.phase == RulePhase::PICKING && still());
  joy(100); run(50); joy(0); press(REMOTE_BTN_A); tap(); run(200);  // the remote makes no rules
  assert(app.phase == RulePhase::PICKING && app.rule == RuleAction::NONE && still());
  assert(!batears::appRule(app.attemptId + 1, 1) && !batears::appRule(app.attemptId, 0) && !batears::appRule(app.attemptId, 8));
  assert(rule(RuleAction::HAPPY) && !rule(RuleAction::STOP));  // one at a time
  run(2600);
  assert(heard(RuleNote::RULE_ACCEPTED) && app.phase == RulePhase::RUNNING && app.rule == RuleAction::HAPPY && rolling());
  assert(!rule(RuleAction::STOP));  // change the rule first
  dist(15); run(100);
  assert(heard(RuleNote::JUST_FOR_FUN) && app.count == 0 && app.stars == 0);
  dist(US_MAX_CM); run(100);
  assert(input(RuleInput::CHANGE_RULE) && app.phase == RulePhase::PICKING && still());
  assert(rule(RuleAction::STOP));
  run(2600);
  dist(15); run(500);
  assert(heard(RuleNote::STAR_EARNED) && app.count == 1 && app.stars == 1 && still());
  dist(US_MAX_CM); run(1500);
  assert(input(RuleInput::CHANGE_RULE) && rule(RuleAction::STOP));
  run(2600);
  dist(15); run(300);
  assert(app.phase == RulePhase::ASKING && app.stars == 2 && lastBig == "A different thing?");
  assert(!input(RuleInput::GO_ON) && input(RuleInput::YES));
  dist(US_MAX_CM); run(100);
  assert(app.phase == RulePhase::DONE && app.stars == 3 && store.best[12] == 3);
  assert(!input(RuleInput::LEAVE));
  const int n = told;
  run(5000);
  RuleMissionView v;
  assert(left && told == n && !batears::appState(v));  // done was the last word
  printf("app: 3.3 played from the app, all three stars saved\n");
}

static void app_plays_silly_rules() {
  store.best[13] = 0;
  openForApp(14);
  static const RuleAction kGood[5][2] = {{RuleAction::BACK, RuleAction::SPIN}, {RuleAction::STOP, RuleAction::BACK}, {RuleAction::HAPPY, RuleAction::BEEP},
                                         {RuleAction::STOP, RuleAction::BEEP}, {RuleAction::GO, RuleAction::GO}};
  auto act = [&](RuleAction a) {
    assert(app.scene >= 0 && !strcmp(kScenes[app.scene][0], lastBig.c_str()));
    assert(rule(a));
    run(1500);
    if (app.scene != 4) dist(15);
    for (int i = 0; i < 700 && app.phase == RulePhase::RUNNING; i++) run(10);
    dist(US_MAX_CM);
  };
  bool idea = false, wrong = false;
  while (app.phase != RulePhase::DONE) {
    const int sc = app.scene;
    if (!wrong) {
      act(RuleAction::FACE);
      assert(heard(RuleNote::SCENE_WRONG) && app.phase == RulePhase::RESULT && !rule(RuleAction::STOP));
      wrong = true;
      run(2100);
      assert(app.phase == RulePhase::PICKING && app.scene == sc);
    }
    act(kGood[sc][0]);
    if (app.phase == RulePhase::DONE) break;
    assert(app.phase == RulePhase::RESULT);
    notes = 0;
    run(2100);
    if (app.phase == RulePhase::ASKING) {
      assert(input(RuleInput::YES));
      run(50);
      assert(app.phase == RulePhase::PICKING && app.anotherIdea && app.scene == sc);
      assert(rule(kGood[sc][0]));  // taken, and then refused by the mission
      run(50);
      assert(heard(RuleNote::RULE_REFUSED) && app.phase == RulePhase::PICKING && lastBig == "Same idea!");
      run(1600);
      act(kGood[sc][1]);
      idea = true;
      run(2100);
      assert(!app.anotherIdea);
    }
  }
  run(5000);
  assert(idea && left && store.best[13] == 3);
  printf("app: 3.4 played from the app, all three stars saved\n");
}

static void app_plays_treasure_guard() {
  store.best[14] = 0;
  openForApp(15);
  assert(rule(RuleAction::BACK));  // not a command of the guard
  run(50);
  assert(heard(RuleNote::RULE_REFUSED) && app.phase == RulePhase::PICKING);
  assert(rule(RuleAction::BEEP));
  run(1600);
  for (int i = 0; i < 3; i++) { dist(15); run(400); dist(US_MAX_CM); run(1000); assert(app.count == i + 1 && still()); }
  RuleMissionView v;
  assert(batears::appState(v) && v.guarding && v.guardMs > 4000 && v.guardMs < 7000 && v.seq == app.seq && v.note == RuleNote::NONE);
  const int n = told;
  run(3000);
  assert(told == n);  // the clock alone is not news
  assert(input(RuleInput::LEAVE));  // the star is saved first
  run(50);
  assert(app.phase == RulePhase::DONE && app.stars == 1 && store.best[14] == 1);
  run(5000);
  assert(left);
  printf("app: 3.5 played from the app, left with one star\n");
}

static void app_safety_and_leaving() {
  openForApp(13);
  assert(rule(RuleAction::BEEP));
  run(2600);
  dist(5); run(50);
  assert(app.phase == RulePhase::WAITING && app.wait == RuleWait::TOO_CLOSE && still());
  assert(!rule(RuleAction::STOP));  // a rule does not skip the safety stop
  dist(US_MAX_CM); run(3000);
  assert(still());
  assert(input(RuleInput::GO_ON));
  run(1500);
  assert(app.phase == RulePhase::RUNNING && app.wait == RuleWait::NONE && rolling());
  btn(REMOTE_BTN_A, true); btn(REMOTE_BTN_B, true); run(REMOTE_STOP_HOLD_MS + 50);  // the remote still stops it
  btn(REMOTE_BTN_A, false); btn(REMOTE_BTN_B, false); run(30);
  assert(app.wait == RuleWait::STOPPED && still());
  press(REMOTE_BTN_A); run(1500);
  assert(rolling() && app.player == RulePlayer::APP);
  const int before = store.commits;
  assert(input(RuleInput::LEAVE) && still());  // while rolling, no star: nothing to save
  run(10);
  assert(still() && left && app.phase == RulePhase::ENDED && store.commits == before);
  assert(!input(RuleInput::LEAVE) && !batears::appJoin(app.attemptId));
  // leaving before the game starts
  openMission(13); poll();
  assert(batears::appJoin(app.attemptId) && input(RuleInput::LEAVE));
  run(20);
  assert(left && app.phase == RulePhase::ENDED);
  printf("app: safety stops hold, leaving ends the mission\n");
}

static void app_lost_and_back() {
  store.best[12] = 0;
  openForApp(13);
  assert(rule(RuleAction::STOP));
  run(2600);
  dist(15); run(300); dist(US_MAX_CM); run(1500);
  assert(app.stars == 1 && rolling());
  link(false);
  assert(still());  // at once, not at the next tick
  run(3000);
  assert(still() && lastBig == "App lost" && app.phase == RulePhase::WAITING && app.wait == RuleWait::APP_LOST && app.player == RulePlayer::REMOTE);
  tap(); run(1500);
  assert(rolling());  // the remote plays on
  link(true); run(50);
  assert(rolling() && !batears::appJoin(app.attemptId) && !input(RuleInput::CHANGE_RULE));  // not while it moves
  press(REMOTE_BTN_B); run(50);
  assert(batears::appJoin(app.attemptId));
  run(50);
  assert(app.player == RulePlayer::APP && lastBig == "Look at the app" && app.stars == 1);
  // the phone sleeps: A held takes the mission over, a short A does not
  press(REMOTE_BTN_A); run(200);
  assert(app.player == RulePlayer::APP);
  btn(REMOTE_BTN_A, true); run(BAT_TAKE_MS + 100); btn(REMOTE_BTN_A, false); run(1600);
  assert(app.player == RulePlayer::REMOTE && app.phase == RulePhase::PICKING && lastBig == "< STOP >");
  press(REMOTE_BTN_A); run(2600);
  assert(rolling() && app.phase == RulePhase::RUNNING);
  press(REMOTE_BTN_B); run(50); press(REMOTE_BTN_B); run(50);
  assert(app.phase == RulePhase::DONE && store.best[12] == 1);  // the star from before the loss
  run(5000);
  assert(left);
  printf("app: lost while rolling: stopped, stars kept, the remote plays on\n");
}

static void who_plays() {
  // no answer from the app
  link(true);
  openMission(13); run(2600);
  assert(lastBig == "Look at the app");
  run(BAT_APP_WAIT_MS - 1000);
  assert(lastBig == "Look at the app");
  run(1100);
  assert(lastBig == "< STOP >" && app.player == RulePlayer::REMOTE);
  batears::end(); poll();
  assert(app.phase == RulePhase::ENDED);
  // A: the remote, now
  openMission(13); run(2600);
  press(REMOTE_BTN_A); run(50);
  assert(lastBig == "< STOP >" && app.player == RulePlayer::REMOTE && app.rule == RuleAction::NONE);
  batears::end();
  // the app goes while ELXIE waits for it
  openMission(13); run(2600);
  link(false); run(50);
  assert(lastBig == "< STOP >" && app.player == RulePlayer::REMOTE);
  batears::end();
  // no app
  batears::start(13); step(2600);
  assert(lastBig == "App not connected" && lastSmall == "use the remote");
  step(BAT_NO_APP_MS);
  assert(lastBig == "< STOP >");
  batears::end();
  // 3.1 is not the app's
  RuleMissionView v;
  link(true);
  while (batears::takeAppState(v)) {}
  openMission(11); step(4000);
  assert(!batears::appState(v) && !batears::takeAppState(v) && rolling());
  batears::end();
  link(false);
  printf("app: who plays\n");
}

static void locks() {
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
  treasure_guard();
  locks();
  app_plays_teach_stop();
  app_plays_silly_rules();
  app_plays_treasure_guard();
  app_safety_and_leaving();
  app_lost_and_back();
  who_plays();
  printf("bat ears tests passed\n");
  return 0;
}
