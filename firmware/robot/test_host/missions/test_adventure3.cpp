// Adventure 3 (ELXIE Can See!): Missions 3.1-3.5 through the runner with the fake children and store.
// The robot side (src/blocks/bat_ears) is played here by hand: ELXIE's own wheels, the front
// distance, and the rule events it reports.
#include "test_common.h"
#include "adventure3/Adventure3Config.h"
#include "adventure3/SightTracker.h"

namespace
{
constexpr int16_t CRUISE = 46; // about 18 % of 255: ELXIE's slow roll

struct SenseSim : Sim
{
    bool self = true;
    SenseEvent pending;
    void stepOnce(int16_t l, int16_t r)
    {
        Observation o;
        o.leftOut = l;
        o.rightOut = r;
        o.distanceCm = dist;
        o.selfDriving = self;
        o.sense = pending;
        pending = SenseEvent();
        now += 20;
        last = run.step(now, o);
        for (uint8_t i = 0; i < last.feedbackCount; i++) { log.push_back(last.feedback[i]); logT.push_back(now); }
    }
    void wait(int ms, int16_t wheels = 0) { for (int t = 0; t < ms; t += 20) stepOnce(wheels, wheels); }
    void open(MissionId m)
    {
        for (uint8_t i = 0; i < (uint8_t)m - 1; i++) store.kids[101].best[i] = 1;
        CHECK(run.startAttempt(m, now) == MissionRunner::BeginResult::OK);
        self = false;
        wait(1200);
        self = true;
        CHECK(run.phase() == Phase::RUNNING);
    }
    void event(SenseEvent::Kind k, RuleAction a = RuleAction::NONE, bool yes = false, bool performed = true)
    {
        pending.kind = k;
        pending.action = a;
        pending.yes = yes;
        pending.performed = performed;
        stepOnce(0, 0);
    }
    // ELXIE rolls, something appears at `cm`; ELXIE stops (or not) and it stays `holdMs`, then goes.
    void sighting(int16_t cm, int holdMs = 800, bool stops = true, int16_t drive = CRUISE)
    {
        dist = -1;
        wait(400, drive);
        dist = cm;
        if (stops) wait(holdMs, 0);
        else wait(holdMs, drive);
        dist = -1;
        wait(400, 0); // gone, ELXIE waits a moment before it rolls on
    }
    int lastArg(FeedbackKind k) { int a = -1; for (auto &f : log) if (f.kind == k) a = f.arg; return a; }
    uint8_t best(MissionId m) { return store.kids[101].best[(uint8_t)m - 1]; }
};

void tracker_basics()
{
    SightTracker t;
    Observation o;
    o.selfDriving = true;
    Ms now = 0;
    o.leftOut = o.rightOut = CRUISE;
    o.distanceCm = -1;
    t.update(now += 20, o);
    // seen while driving and stopped in the same step
    o.distanceCm = 15; o.leftOut = o.rightOut = 0;
    SightTracker::Update u = t.update(now += 20, o);
    CHECK(u.seen && u.stopped && t.wasMoving() && t.stoppedInTime() && !t.late());
    // 25 cm is between seen and clear: still there
    o.distanceCm = 25;
    for (int i = 0; i < 30; i++) CHECK(!t.update(now += 20, o).gone);
    // no echo for the clear hold = gone
    o.distanceCm = -1;
    bool gone = false;
    for (int i = 0; i < 20 && !gone; i++) gone = t.update(now += 20, o).gone;
    CHECK(gone && !t.inSight() && t.heldMs() >= 600);
    // a still ELXIE that sees something did not "stop"
    SightTracker s;
    o.distanceCm = 10;
    u = s.update(20, o);
    CHECK(u.seen && !u.stopped && !s.wasMoving());
    // a reversal passes through zero: still counts as driving
    SightTracker r;
    o.distanceCm = -1; o.leftOut = o.rightOut = -CRUISE;
    r.update(1000, o);
    o.leftOut = o.rightOut = 0;
    r.update(1020, o);
    o.distanceCm = 18;
    u = r.update(1040, o);
    CHECK(u.seen && r.wasMoving());
    // not self-driving: dropped
    o.selfDriving = false;
    r.update(1060, o);
    CHECK(!r.inSight());
    // the way it was rolling
    CHECK(!t.wasBackward());
    SightTracker b;
    o.selfDriving = true; o.distanceCm = -1; o.leftOut = o.rightOut = -CRUISE;
    b.update(2000, o);
    o.distanceCm = 15; o.leftOut = o.rightOut = 0;
    b.update(2020, o);
    CHECK(b.wasBackward());
}

void peekaboo_win_then_bonus()
{
    SenseSim s;
    s.open(MissionId::M3_1);
    s.sighting(15);
    s.sighting(18);
    CHECK(s.count(FeedbackKind::SENSE_SEEN) == 2 && s.count(FeedbackKind::SENSE_STARS) == 0);
    s.sighting(5); // came in too close
    CHECK(s.count(FeedbackKind::SENSE_TOO_CLOSE) == 1 && s.count(FeedbackKind::SENSE_SEEN) == 2);
    s.sighting(12);
    CHECK(s.lastArg(FeedbackKind::SENSE_SEEN) == 3 && s.lastArg(FeedbackKind::SENSE_STARS) == 1 &&
          s.count(FeedbackKind::SENSE_ASK) == 1);
    s.self = false; // ELXIE asks
    s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, false);
    CHECK(s.run.phase() == Phase::RUNNING);
    s.self = true;
    s.sighting(16);
    CHECK(s.count(FeedbackKind::SENSE_ASK) == 2);
    s.self = false;
    s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_1) == 2);
    CHECK(s.store.kids[101].evidence[10] == (OBJECTIVE_COMPLETION | OBJECTIVE_BONUS));
}

void peekaboo_long_one()
{
    SenseSim s;
    s.open(MissionId::M3_1);
    s.sighting(15, 2900); // just too short
    CHECK(s.count(FeedbackKind::SENSE_EXTRA) == 0);
    s.dist = -1; s.wait(400, CRUISE);
    s.dist = 15; s.wait(3100, 0);
    CHECK(s.count(FeedbackKind::SENSE_EXTRA) == 0); // it still has to go away
    s.dist = -1; s.wait(400, 0);
    CHECK(s.count(FeedbackKind::SENSE_EXTRA) == 1 && s.count(FeedbackKind::SENSE_STARS) == 0);
    s.sighting(15); // the win brings both stars
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 2 && s.count(FeedbackKind::SENSE_ASK) == 1);
    s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_1) == 3);
    // the long one alone is no win: leaving saves nothing
    SenseSim u;
    u.open(MissionId::M3_1);
    u.sighting(15, 3500);
    u.event(SenseEvent::Kind::LEAVE);
    CHECK(u.count(FeedbackKind::SENSE_EXTRA) == 1 && u.run.phase() == Phase::RUNNING && u.store.commits == 0);
    // too close, or ELXIE did not stop: a long hold does not count
    SenseSim v;
    v.open(MissionId::M3_1);
    v.sighting(5, 3500);
    v.sighting(15, 3500, false);
    CHECK(v.count(FeedbackKind::SENSE_EXTRA) == 0);
}

void peekaboo_rules_out_cheats()
{
    SenseSim s;
    s.open(MissionId::M3_1);
    // ELXIE standing still: a hand is not a peekaboo
    s.dist = 10;
    s.wait(600, 0);
    s.dist = -1;
    s.wait(600, 0);
    CHECK(s.count(FeedbackKind::SENSE_SEEN) == 0);
    // ELXIE did not stop in time (robot fault): not counted
    s.sighting(15, 800, false);
    CHECK(s.count(FeedbackKind::SENSE_SEEN) == 0);
    // not self-driving (waiting): nothing counts
    s.self = false;
    s.sighting(15);
    s.self = true;
    CHECK(s.count(FeedbackKind::SENSE_SEEN) == 0);
    // a hint after a while without a peekaboo; leaving with no stars saves nothing
    s.wait(21000);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1);
    s.event(SenseEvent::Kind::LEAVE);
    CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
}

void peekaboo_leave_with_one_star()
{
    SenseSim s;
    s.open(MissionId::M3_1);
    for (int i = 0; i < 3; i++) s.sighting(15);
    s.self = false;
    s.event(SenseEvent::Kind::LEAVE);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_1) == 1);
}

// ELXIE shuffles forward and back; a red light is a hand held in front.
void freeze_game(SenseSim &s, int correct, bool backward = false)
{
    for (int r = 0; r < cfg::FREEZE_ROUNDS; r++)
    {
        if (r < correct) s.sighting(15, 900, true, backward && r % 2 ? -CRUISE : CRUISE);
        else s.sighting(15, 900, false); // ELXIE kept moving: a miss
    }
}

void freeze_two_games_in_a_row()
{
    SenseSim s;
    s.open(MissionId::M3_2);
    freeze_game(s, 4); // 4 of 6: lost
    CHECK(s.count(FeedbackKind::FREEZE_GAME) == 1 && s.lastArg(FeedbackKind::FREEZE_GAME) == 4 &&
          s.count(FeedbackKind::SENSE_STARS) == 0);
    CHECK(s.count(FeedbackKind::FREEZE_OK) == 4 && s.count(FeedbackKind::FREEZE_MISS) == 2);
    freeze_game(s, 5); // won: ★
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 1 && s.run.phase() == Phase::RUNNING);
    freeze_game(s, 6); // won again: the bonus
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_2) == 2);
}

void freeze_backward()
{
    SenseSim s;
    s.open(MissionId::M3_2);
    freeze_game(s, 4, true); // caught going backward, but the game is lost
    CHECK(s.count(FeedbackKind::SENSE_STARS) == 0);
    freeze_game(s, 6); // won, forward only: the lost game's backward freeze is gone
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 1);
    freeze_game(s, 0);
    freeze_game(s, 5, true); // won with a backward freeze
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 2 && s.run.phase() == Phase::RUNNING);
    s.event(SenseEvent::Kind::LEAVE);
    s.wait(200);
    CHECK(s.store.kids[101].evidence[11] == (OBJECTIVE_COMPLETION | OBJECTIVE_ANOTHER));
    // the guide's way: all three in two games. The last round is a "too close" miss: nothing is dropped
    SenseSim u;
    u.open(MissionId::M3_2);
    freeze_game(u, 6, true);
    for (int r = 0; r < 5; r++) u.sighting(15, 900);
    u.sighting(5, 900);
    u.wait(200);
    CHECK(u.run.phase() == Phase::COMPLETED && u.best(MissionId::M3_2) == 3 && u.lastArg(FeedbackKind::CELEBRATE) == 3);
}

void freeze_short_and_late_red_lights()
{
    SenseSim s;
    s.open(MissionId::M3_2);
    s.sighting(15, 200); // too short: not a round
    CHECK(s.count(FeedbackKind::FREEZE_OK) + s.count(FeedbackKind::FREEZE_MISS) == 0);
    s.sighting(5, 900); // too close: a miss
    CHECK(s.count(FeedbackKind::SENSE_TOO_CLOSE) == 1 && s.lastArg(FeedbackKind::FREEZE_MISS) == 1);
    // ELXIE moves while the hand is still there: a miss
    s.dist = -1;
    s.wait(400, CRUISE);
    s.dist = 15;
    s.wait(400, 0);
    s.wait(300, CRUISE);
    s.dist = -1;
    s.wait(400, 0);
    CHECK(s.lastArg(FeedbackKind::FREEZE_MISS) == 2);
    // won then lost: the run is broken, leaving keeps ★
    freeze_game(s, 0);
    freeze_game(s, 6);
    freeze_game(s, 3);
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 1 && s.run.phase() == Phase::RUNNING);
    s.event(SenseEvent::Kind::LEAVE);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_2) == 1);
}

void teach_stop()
{
    const auto STOP = RuleAction::STOP;
    SenseSim s;
    s.open(MissionId::M3_3);
    s.event(SenseEvent::Kind::RULE_SET, RuleAction::GO); // not a command of 3.3
    CHECK(s.lastArg(FeedbackKind::RULE_REFUSED) == (int)RuleAction::GO && s.count(FeedbackKind::RULE_OK) == 0);
    s.event(SenseEvent::Kind::RULE_FIRED, STOP); // no rule yet: ignored
    CHECK(s.count(FeedbackKind::RULE_TRIGGERED) == 0);
    for (RuleAction a : {RuleAction::BACK, RuleAction::HAPPY, RuleAction::BEEP, RuleAction::FACE, RuleAction::SPIN})
    {
        s.event(SenseEvent::Kind::RULE_SET, a); // just for fun: no star, no question
        s.event(SenseEvent::Kind::RULE_FIRED, a);
        s.event(SenseEvent::Kind::RULE_FIRED, a);
        CHECK(s.lastArg(FeedbackKind::RULE_OK) == (int)a && s.lastArg(FeedbackKind::RULE_TRIGGERED) == 0);
    }
    CHECK(s.count(FeedbackKind::SENSE_STARS) + s.count(FeedbackKind::SENSE_ASK) == 0);
    s.event(SenseEvent::Kind::RULE_SET, STOP);
    s.event(SenseEvent::Kind::RULE_FIRED, STOP);
    CHECK(s.lastArg(FeedbackKind::RULE_TRIGGERED) == 1 && s.lastArg(FeedbackKind::SENSE_STARS) == 1 &&
          s.count(FeedbackKind::SENSE_ASK) == 0);
    s.event(SenseEvent::Kind::RULE_FIRED, STOP); // the same run: a question, but no second star
    CHECK(s.count(FeedbackKind::SENSE_ASK) == 1 && s.count(FeedbackKind::SENSE_STARS) == 1);
    s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, false);
    CHECK(s.run.phase() == Phase::RUNNING);
    s.event(SenseEvent::Kind::RULE_SET, STOP); // STOP sent again: a second run
    CHECK(s.count(FeedbackKind::SENSE_STARS) == 1);
    s.event(SenseEvent::Kind::RULE_FIRED, STOP);
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 2 && s.count(FeedbackKind::SENSE_ASK) == 2);
    s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_3) == 3);
    // yes in the first run: the bonus ends it without the second star
    SenseSim u;
    u.open(MissionId::M3_3);
    u.event(SenseEvent::Kind::RULE_SET, STOP);
    u.event(SenseEvent::Kind::RULE_FIRED, STOP);
    u.event(SenseEvent::Kind::RULE_FIRED, STOP);
    u.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, true);
    u.wait(200);
    CHECK(u.store.kids[101].evidence[12] == (OBJECTIVE_COMPLETION | OBJECTIVE_BONUS));
}

// ---- 3.4: the good answers of each scene, as in the Star Guide
struct Answers { RuleAction a, b; };
constexpr Answers kAnswers[SCENE_COUNT] = {
    {RuleAction::BACK, RuleAction::SPIN},  {RuleAction::STOP, RuleAction::BACK}, {RuleAction::HAPPY, RuleAction::BEEP},
    {RuleAction::STOP, RuleAction::BEEP},  {RuleAction::GO, RuleAction::NONE}};

int sceneNow(SenseSim &s) { return s.lastArg(FeedbackKind::SCENE_NEXT); }
void act(SenseSim &s, RuleAction a, bool performed = true)
{
    s.event(SenseEvent::Kind::RULE_SET, a);
    s.event(SenseEvent::Kind::RULE_FIRED, a, false, performed);
}
bool asked(SenseSim &s) { return !s.last.feedbackCount ? false : s.last.feedback[s.last.feedbackCount - 1].kind == FeedbackKind::SENSE_ASK; }
void answer(SenseSim &s, bool yes) { s.event(SenseEvent::Kind::ANSWER, RuleAction::NONE, yes); }
// Solve the scene on the first try; say no to another idea.
void solve(SenseSim &s) { act(s, kAnswers[sceneNow(s)].a); if (asked(s)) answer(s, false); }

void silly_rules_every_answer()
{
    int seen = 0;
    SenseSim s;
    s.open(MissionId::M3_4);
    s.wait(20);
    for (int round = 0; round < SCENE_COUNT; round++)
    {
        const int scene = sceneNow(s);
        CHECK(scene >= 0 && scene < SCENE_COUNT && !(seen & (1 << scene))); // all five, each once
        seen |= 1 << scene;
        for (int a = 1; a <= RULE_ACTION_MAX; a++)
        {
            const RuleAction r = (RuleAction)a;
            if (r == kAnswers[scene].a || r == kAnswers[scene].b) continue;
            const int wrong = s.count(FeedbackKind::SCENE_WRONG);
            act(s, r);
            CHECK(s.count(FeedbackKind::SCENE_WRONG) == wrong + 1 && sceneNow(s) == scene);
            s.event(SenseEvent::Kind::RULE_FIRED, r); // one answer per rule sent
            CHECK(s.count(FeedbackKind::SCENE_WRONG) == wrong + 1);
        }
        act(s, round % 2 && kAnswers[scene].b != RuleAction::NONE ? kAnswers[scene].b : kAnswers[scene].a);
        CHECK(s.lastArg(FeedbackKind::SCENE_SOLVED) == round + 1);
        CHECK(asked(s) == (kAnswers[scene].b != RuleAction::NONE));
        if (asked(s)) answer(s, false);
        CHECK(s.count(FeedbackKind::SENSE_STARS) == (round >= 2)); // retries are fine for the first star
    }
    CHECK(seen == (1 << SCENE_COUNT) - 1 && s.run.phase() == Phase::RUNNING);
    // after a wrong try, three in a row on the first try still win the bonus
    solve(s); solve(s);
    CHECK(s.run.phase() == Phase::RUNNING);
    solve(s);
    s.wait(200);
    CHECK(s.store.kids[101].evidence[13] == (OBJECTIVE_COMPLETION | OBJECTIVE_BONUS));
}

void silly_rules_all_three()
{
    SenseSim s;
    s.open(MissionId::M3_4);
    s.wait(20);
    int solved = 0;
    while (kAnswers[sceneNow(s)].b == RuleAction::NONE) { solve(s); solved++; } // a clear road has one answer
    const int scene = sceneNow(s);
    act(s, kAnswers[scene].a, false); // blocked: neither right nor wrong
    CHECK(s.count(FeedbackKind::RULE_BLOCKED) == 1 && s.count(FeedbackKind::SCENE_WRONG) == 0);
    s.event(SenseEvent::Kind::RULE_FIRED, kAnswers[scene].a);
    solved++;
    CHECK(asked(s));
    answer(s, true);
    CHECK(sceneNow(s) == scene);
    s.event(SenseEvent::Kind::RULE_SET, kAnswers[scene].a); // the same idea again
    CHECK(s.count(FeedbackKind::RULE_REFUSED) == 1);
    act(s, RuleAction::FACE); // a wrong other idea does not break the row
    CHECK(s.count(FeedbackKind::SCENE_WRONG) == 1 && sceneNow(s) == scene);
    act(s, kAnswers[scene].b);
    CHECK(s.count(FeedbackKind::SENSE_EXTRA) == 1 && s.count(FeedbackKind::SENSE_STARS) == 0 && sceneNow(s) != scene);
    while (solved < 3)
    {
        act(s, kAnswers[sceneNow(s)].a);
        CHECK(!asked(s)); // the second star's goal is met: no more questions
        solved++;
    }
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_4) == 3);
}

void silly_rules_order_varies()
{
    int firsts = 0;
    SenseSim s;
    for (int i = 0; i < 40; i++)
    {
        s.open(MissionId::M3_4);
        s.wait(20);
        firsts |= 1 << sceneNow(s);
        s.run.cancel(s.now);
    }
    CHECK(firsts == (1 << SCENE_COUNT) - 1);
}

void treasure_guard()
{
    SenseSim s;
    s.open(MissionId::M3_5);
    s.self = false; // editing the rule
    s.wait(21000);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1);
    s.event(SenseEvent::Kind::RULE_SET, RuleAction::BEEP);
    s.self = true; // guarding
    s.wait(1000);
    s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::BEEP);
    s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::BEEP);
    // a break (the child edits the rule) starts a new guard
    s.self = false;
    s.wait(400);
    s.self = true;
    s.wait(400);
    s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::BEEP);
    CHECK(s.lastArg(FeedbackKind::RULE_TRIGGERED) == 1 && s.count(FeedbackKind::SENSE_STARS) == 0);
    // a fire while not guarding does not count
    s.self = false;
    s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::BEEP);
    CHECK(s.count(FeedbackKind::RULE_TRIGGERED) == 3);
    s.self = true;
    s.wait(200);
    for (int i = 0; i < 3; i++) { s.wait(2000); s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::BEEP); }
    CHECK(s.lastArg(FeedbackKind::RULE_TRIGGERED) == 3 && s.lastArg(FeedbackKind::SENSE_STARS) == 1);
    CHECK(s.run.phase() == Phase::RUNNING);
    s.wait(55000); // the same guard reaches a minute
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_5) == 2);
    // 3.5 is Adventure 3's checkride: Adventure 4 would open
    ProgressView v;
    s.store.read(101, 1, v);
    CHECK(progression::isCheckride(MissionId::M3_5) && progression::unlocked(MissionId::M4_1, v.bestStars));
}

void guard_two_plans()
{
    SenseSim s;
    s.open(MissionId::M3_5);
    const auto guard = [&](RuleAction a, int catches) {
        s.event(SenseEvent::Kind::RULE_SET, a);
        s.wait(100);
        for (int i = 0; i < catches; i++) { s.wait(500); s.event(SenseEvent::Kind::RULE_FIRED, a); }
    };
    s.event(SenseEvent::Kind::RULE_SET, RuleAction::HAPPY); // not a guard command
    CHECK(s.count(FeedbackKind::RULE_REFUSED) == 1);
    guard(RuleAction::STOP, 3);
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 1);
    guard(RuleAction::STOP, 3); // the same command: no new plan
    guard(RuleAction::BEEP, 2); // too few catches
    CHECK(s.count(FeedbackKind::SENSE_STARS) == 1);
    guard(RuleAction::BEEP, 3);
    CHECK(s.lastArg(FeedbackKind::SENSE_STARS) == 2 && s.run.phase() == Phase::RUNNING);
    s.wait(57000);
    CHECK(s.run.phase() == Phase::RUNNING); // a minute of this guard, not of the mission
    s.wait(2000);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_5) == 3);
}

void guard_leave_with_one_star_and_locks()
{
    SenseSim s;
    s.open(MissionId::M3_5);
    s.event(SenseEvent::Kind::RULE_SET, RuleAction::FACE);
    for (int i = 0; i < 3; i++) { s.wait(500); s.event(SenseEvent::Kind::RULE_FIRED, RuleAction::FACE); }
    s.event(SenseEvent::Kind::LEAVE);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M3_5) == 1);
    // Adventure 3 stays closed until all of Adventure 2 has a star
    Sim t;
    for (uint8_t i = 0; i < 9; i++) t.store.kids[101].best[i] = 1;
    CHECK(t.run.startAttempt(MissionId::M3_1, t.now) == MissionRunner::BeginResult::LOCKED);
    // a child switch during play cancels: nothing saved
    SenseSim u;
    u.open(MissionId::M3_1);
    u.sighting(15);
    u.prof.active_ = 1;
    u.wait(40);
    CHECK(u.run.phase() == Phase::CANCELLED && u.store.commits == 0);
}
} // namespace

void run_adventure3_tests()
{
    tracker_basics();
    peekaboo_win_then_bonus();
    peekaboo_long_one();
    peekaboo_rules_out_cheats();
    peekaboo_leave_with_one_star();
    freeze_two_games_in_a_row();
    freeze_backward();
    freeze_short_and_late_red_lights();
    teach_stop();
    silly_rules_every_answer();
    silly_rules_all_three();
    silly_rules_order_varies();
    treasure_guard();
    guard_two_plans();
    guard_leave_with_one_star_and_locks();
}
