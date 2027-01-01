// Adventure 4 (Road Builders): Missions 4.1-4.7 through the runner with the fake children and store.
// The robot side (src/blocks/road_runner) is played here by hand: runs start and end, and while
// following the heading turns and curves are counted.
#include "test_common.h"
#include "adventure4/Adventure4Config.h"

namespace
{
struct RoadSim : Sim
{
    RoadState road;
    RoadEvent pending;
    void stepOnce()
    {
        Observation o;
        o.road = road;
        o.roadEvent = pending;
        pending = RoadEvent();
        now += 20;
        last = run.step(now, o);
        for (uint8_t i = 0; i < last.feedbackCount; i++) { log.push_back(last.feedback[i]); logT.push_back(now); }
    }
    void wait(int ms) { for (int t = 0; t < ms; t += 20) stepOnce(); }
    void open(MissionId m)
    {
        for (uint8_t i = 0; i < (uint8_t)m - 1; i++) store.kids[101].best[i] = 1;
        CHECK(run.startAttempt(m, now) == MissionRunner::BeginResult::OK);
        wait(1200);
        CHECK(run.phase() == Phase::RUNNING);
    }
    void start(uint8_t speed = 1)
    {
        pending.kind = RoadEvent::Kind::START;
        pending.speed = speed;
        road = RoadState();
        road.following = true;
        road.speed = speed;
        stepOnce();
    }
    // follow for ms, turning `deg` evenly, counting `curves`
    void follow(int ms, int32_t deg = 0, uint8_t curves = 0)
    {
        const int32_t from = road.turnDeg;
        for (int t = 20; t <= ms; t += 20)
        {
            road.turnDeg = from + (int32_t)((int64_t)deg * t / ms);
            if (curves && t * curves / ms > road.curves) road.curves = (uint8_t)(t * curves / ms);
            stepOnce();
        }
        road.curves = curves > road.curves ? curves : road.curves;
    }
    void end(RoadEnd how, uint32_t followMs)
    {
        road.following = false;
        pending.kind = RoadEvent::Kind::END;
        pending.end = how;
        pending.followMs = followMs;
        stepOnce();
    }
    void run1(RoadEnd how, int ms, uint8_t speed = 1, int32_t deg = 0, uint8_t curves = 0)
    {
        start(speed);
        follow(ms, deg, curves);
        end(how, (uint32_t)ms);
        wait(200);
    }
    void answer(bool yes) { pending.kind = RoadEvent::Kind::ANSWER; pending.yes = yes; stepOnce(); }
    void leave() { pending.kind = RoadEvent::Kind::LEAVE; stepOnce(); wait(200); }
    int lastArg(FeedbackKind k) { int a = -1; for (auto &f : log) if (f.kind == k) a = f.arg; return a; }
    uint8_t best(MissionId m) { return store.kids[101].best[(uint8_t)m - 1]; }
};

void follow_the_line()
{
    RoadSim s;
    s.open(MissionId::M4_1);
    s.run1(RoadEnd::LOST, 5000); // lost before the goal: the lost check is done, no star yet
    CHECK(s.count(FeedbackKind::ROAD_LOST) == 1 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.start();
    s.follow(14000);
    CHECK(s.count(FeedbackKind::ROAD_GOAL) == 0);
    s.follow(1100);
    CHECK(s.count(FeedbackKind::ROAD_GOAL) == 1 && s.lastArg(FeedbackKind::ROAD_STARS) == 1); // goal + earlier lost
    s.end(RoadEnd::STOPPED, 15100);
    s.wait(200);
    s.start();
    s.follow(15100);
    CHECK(s.count(FeedbackKind::ROAD_ASK) == 1);
    s.answer(false);
    CHECK(s.run.phase() == Phase::RUNNING);
    s.end(RoadEnd::LOST, 15100);
    s.start();
    s.follow(15100);
    CHECK(s.count(FeedbackKind::ROAD_ASK) == 2);
    s.answer(true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_1) == 2);
}

void follow_needs_the_lost_check()
{
    RoadSim s;
    s.open(MissionId::M4_1);
    s.run1(RoadEnd::STOPPED, 16000); // the goal but never lost: no star
    CHECK(s.count(FeedbackKind::ROAD_GOAL) == 1 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.run1(RoadEnd::LOST, 1000); // lifted: "I'm lost"
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.leave();
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_1) == 1);
}

void round_and_round()
{
    RoadSim s;
    s.open(MissionId::M4_2);
    s.run1(RoadEnd::LOST, 4000, 1, 300); // not a lap
    CHECK(s.count(FeedbackKind::ROAD_LAP) == 0 && s.lastArg(FeedbackKind::ROAD_TRY) == (int)RoadEnd::LOST);
    s.start();
    s.follow(8000, -360); // clockwise: counts the same
    CHECK(s.lastArg(FeedbackKind::ROAD_LAP) == 1 && s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.end(RoadEnd::LOST, 8000);
    s.start(); // laps count within one run
    s.follow(16000, -720);
    CHECK(s.lastArg(FeedbackKind::ROAD_LAP) == 2 && s.run.phase() == Phase::RUNNING);
    s.follow(8000, -360);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_2) == 2);
}

// A strip of tape across the circle: laps count there and nowhere else.
void start_line()
{
    RoadSim s;
    s.open(MissionId::M4_2);
    s.start();
    s.follow(500, 5);
    s.road.marks = 1; // over the line soon after the start: the lap begins here
    s.follow(5000, 350); // an uneven circle: turned 355 degrees, but not back at the line yet
    s.follow(1000, 8);
    CHECK(s.count(FeedbackKind::ROAD_LAP) == 0);
    s.road.marks = 2;
    s.follow(100, 0);
    CHECK(s.lastArg(FeedbackKind::ROAD_LAP) == 1);
    s.road.marks = 3; // a dark spot just after it: no lap
    s.follow(3000, 200);
    CHECK(s.count(FeedbackKind::ROAD_LAP) == 1);
    s.follow(3000, 150);
    s.road.marks = 4;
    s.follow(100, 0);
    CHECK(s.lastArg(FeedbackKind::ROAD_LAP) == 2);
    s.follow(6000, 425); // missed the line: the lap counts a little later
    CHECK(s.lastArg(FeedbackKind::ROAD_LAP) == 3);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_2) == 2);

    RoadSim t; // put down half way round: the line starts the lap, not the place ELXIE was put
    t.open(MissionId::M4_2);
    t.start();
    t.follow(3000, -180);
    t.road.marks = 1;
    t.follow(3000, -190);
    CHECK(t.count(FeedbackKind::ROAD_LAP) == 0);
    t.follow(3000, -168);
    t.road.marks = 2;
    t.follow(100, 0);
    CHECK(t.lastArg(FeedbackKind::ROAD_LAP) == 1);

    RoadSim u; // put down on the line: crossed for the first time a lap later
    u.open(MissionId::M4_2);
    u.start();
    u.follow(6000, 358);
    u.road.marks = 1;
    u.follow(100, 0);
    CHECK(u.lastArg(FeedbackKind::ROAD_LAP) == 1);
    u.follow(1000, 20);
    CHECK(u.count(FeedbackKind::ROAD_LAP) == 1); // not twice

    RoadSim v; // no line: whole turns, the error does not add up
    v.open(MissionId::M4_2);
    v.start();
    v.follow(12000, 715);
    CHECK(v.lastArg(FeedbackKind::ROAD_LAP) == 1);
    v.follow(200, 5);
    CHECK(v.lastArg(FeedbackKind::ROAD_LAP) == 2);
}

void build_a_road()
{
    RoadSim s;
    s.open(MissionId::M4_3);
    s.run1(RoadEnd::FINISH, 1000); // put down on the pad: not a road
    CHECK(s.count(FeedbackKind::ROAD_FINISH) == 0 && s.count(FeedbackKind::ROAD_TRY) == 1);
    s.run1(RoadEnd::FINISH, 8000);
    CHECK(s.lastArg(FeedbackKind::ROAD_FINISH) == 8 && s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::FINISH, 10000); // not 1.5 times longer
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 1 && s.run.phase() == Phase::RUNNING);
    s.run1(RoadEnd::FINISH, 12000);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_3) == 2);
}

void road_repair()
{
    RoadSim s;
    s.open(MissionId::M4_4);
    s.run1(RoadEnd::FINISH, 6000); // finished without getting lost first: not a fix
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 0);
    s.run1(RoadEnd::LOST, 500); // lifted at once: not the broken road
    CHECK(s.count(FeedbackKind::ROAD_LOST) == 0);
    s.run1(RoadEnd::LOST, 4000);
    CHECK(s.count(FeedbackKind::ROAD_LOST) == 1);
    s.run1(RoadEnd::FINISH, 6000);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1 && s.count(FeedbackKind::ROAD_ASK) == 0);
    s.run1(RoadEnd::LOST, 4000);
    s.run1(RoadEnd::FINISH, 6000);
    CHECK(s.count(FeedbackKind::ROAD_ASK) == 1);
    s.answer(true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_4) == 2);
}

void too_fast()
{
    RoadSim s;
    s.open(MissionId::M4_5);
    s.run1(RoadEnd::LOST, 6000, 1, 360); // a lap at slow first: no fail yet, no star
    CHECK(s.count(FeedbackKind::ROAD_LAP) == 1 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.run1(RoadEnd::LOST, 3000, 3, 120); // fast leaves the circle
    CHECK(s.lastArg(FeedbackKind::ROAD_LOST) == 3 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.run1(RoadEnd::LOST, 6000, 1, 360); // slow laps after the fail: ★
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.run.phase() == Phase::RUNNING); // slow, then fast failed first
    s.run1(RoadEnd::LOST, 6000, 2, 360); // medium laps, fast failed: the bonus
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_5) == 3);
}

void too_fast_medium_also_fails()
{
    RoadSim s;
    s.open(MissionId::M4_5);
    s.run1(RoadEnd::LOST, 3000, 3, 100);
    s.run1(RoadEnd::LOST, 3000, 1, 400); // slow laps below fast: ★
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::LOST, 1000, 2, 30); // too short to count as leaving the road
    s.run1(RoadEnd::LOST, 3000, 2, 100); // medium fails too, after a slow lap: the second star, though fast failed first
    CHECK(s.run.phase() == Phase::RUNNING && s.lastArg(FeedbackKind::ROAD_STARS) == 2);
    s.run1(RoadEnd::LOST, 3000, 1, 400); // a lap at slow, just below it
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_5) == 3);
}

void too_fast_fast_first()
{
    RoadSim s; // the first and the bonus star in one lap: play goes on for the second
    s.open(MissionId::M4_5);
    s.run1(RoadEnd::LOST, 3000, 3, 100);
    s.run1(RoadEnd::STOPPED, 6000, 2, 360);
    CHECK(s.run.phase() == Phase::RUNNING && s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.store.commits == 0);
    s.run1(RoadEnd::LOST, 1000, 3, 30); // too short to count as leaving the road
    CHECK(s.run.phase() == Phase::RUNNING);
    s.run1(RoadEnd::LOST, 3000, 3, 100); // fast leaves again, now after a slower lap
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_5) == 3);
    RoadSim t; // leaving instead saves the first and the bonus star
    t.open(MissionId::M4_5);
    t.run1(RoadEnd::LOST, 3000, 3, 100);
    t.run1(RoadEnd::STOPPED, 6000, 2, 360);
    t.leave();
    CHECK(t.run.phase() == Phase::COMPLETED);
    CHECK(t.store.kids[101].evidence[19] == (OBJECTIVE_COMPLETION | OBJECTIVE_BONUS));
    RoadSim u; // a lap at a faster speed is no slower lap
    u.open(MissionId::M4_5);
    u.run1(RoadEnd::STOPPED, 6000, 2, 360);
    u.run1(RoadEnd::LOST, 3000, 1, 100);
    CHECK(u.count(FeedbackKind::ROAD_EXTRA) == 0);
}

void too_fast_step_by_step()
{
    RoadSim s;
    s.open(MissionId::M4_5);
    s.run1(RoadEnd::STOPPED, 6000, 1, 360);
    s.run1(RoadEnd::STOPPED, 6000, 2, 360);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 0);
    s.run1(RoadEnd::LOST, 3000, 3, 100); // the first speed that fails, after slower laps
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 1 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.run1(RoadEnd::STOPPED, 6000, 2, -360); // one step slower
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_5) == 3);
}

void twisty_turn()
{
    RoadSim s;
    s.open(MissionId::M4_6);
    s.run1(RoadEnd::LOST, 3000, 2, 90);
    s.run1(RoadEnd::LOST, 5000, 1, 360);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::STOPPED, 5000, 1, 360); // the same speed and way again
    CHECK(s.run.phase() == Phase::RUNNING && s.count(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::STOPPED, 5000, 1, -360); // the other way round
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2);
    s.run1(RoadEnd::STOPPED, 4000, 3, 360); // a second speed laps the small circle too
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_6) == 3);
    // a tight circle: only Slow stays. A Slow lap after one failed speed is not enough, after both it is the bonus
    RoadSim t;
    t.open(MissionId::M4_6);
    t.run1(RoadEnd::LOST, 3000, 3, 90);
    t.run1(RoadEnd::STOPPED, 5000, 1, 360);
    CHECK(t.lastArg(FeedbackKind::ROAD_STARS) == 1 && t.run.phase() == Phase::RUNNING);
    t.run1(RoadEnd::LOST, 3000, 2, 90);
    CHECK(t.run.phase() == Phase::RUNNING);
    t.run1(RoadEnd::STOPPED, 5000, 1, 360);
    CHECK(t.run.phase() == Phase::RUNNING && t.lastArg(FeedbackKind::ROAD_STARS) == 2);
    t.run1(RoadEnd::STOPPED, 5000, 1, -360); // the other way round, after the bonus
    CHECK(t.run.phase() == Phase::COMPLETED && t.best(MissionId::M4_6) == 3);
    // both ways before any speed failed: remembered until the first star
    RoadSim u;
    u.open(MissionId::M4_6);
    u.run1(RoadEnd::STOPPED, 5000, 1, 360);
    u.run1(RoadEnd::STOPPED, 5000, 1, -360);
    CHECK(u.count(FeedbackKind::ROAD_EXTRA) == 1 && u.count(FeedbackKind::ROAD_STARS) == 0);
    u.run1(RoadEnd::LOST, 3000, 2, 90);
    u.run1(RoadEnd::STOPPED, 5000, 1, 360);
    CHECK(u.lastArg(FeedbackKind::ROAD_STARS) == 2 && u.run.phase() == Phase::RUNNING);
}

void roadblock()
{
    RoadSim s;
    s.open(MissionId::M4_1);
    s.run1(RoadEnd::BLOCKED, 1000); // a hand at the start is no roadblock
    CHECK(s.count(FeedbackKind::ROAD_BLOCK) == 0);
    s.run1(RoadEnd::STOPPED, 6000);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 0);
    s.run1(RoadEnd::BLOCKED, 3000);
    CHECK(s.count(FeedbackKind::ROAD_BLOCK) == 1);
    s.run1(RoadEnd::LOST, 4000); // not 5 seconds: the roadblock is used up
    s.run1(RoadEnd::STOPPED, 6000);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 0);
    s.run1(RoadEnd::SAFETY, 3000); // A+B, tilt, edge: no roadblock
    s.run1(RoadEnd::STOPPED, 6000);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 0);
    s.run1(RoadEnd::BLOCKED, 3000);
    s.run1(RoadEnd::BLOCKED, 1000); // the hand came back: go on again
    s.start();
    s.follow(4900);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 0);
    s.follow(200);
    CHECK(s.count(FeedbackKind::ROAD_EXTRA) == 1 && s.count(FeedbackKind::ROAD_STARS) == 0);
    s.follow(10000); // this run also follows 15 s, and "I'm lost" came before
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.count(FeedbackKind::ROAD_ASK) == 0);
    s.end(RoadEnd::LOST, 15100);
    s.start();
    s.follow(15100);
    s.answer(true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_1) == 3);
}

void both_ways_round()
{
    RoadSim s;
    s.open(MissionId::M4_2);
    s.run1(RoadEnd::STOPPED, 8000, 1, 360);
    s.run1(RoadEnd::STOPPED, 8000, 1, 360);
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 1);
    s.start();
    s.follow(8000, -360);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.run.phase() == Phase::RUNNING);
    s.follow(16000, -720);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_2) == 3);
}

void bend_the_road()
{
    RoadSim s;
    s.open(MissionId::M4_3);
    s.run1(RoadEnd::LOST, 4000, 1, 90, 1); // a curve, but no finish
    s.run1(RoadEnd::FINISH, 6000);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::FINISH, 7000, 1, 90, 1);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.run.phase() == Phase::RUNNING);
    s.run1(RoadEnd::FINISH, 9000); // 1.5 times the first one, not the last one
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_3) == 3);
}

void double_trouble()
{
    RoadSim s;
    s.open(MissionId::M4_4);
    s.run1(RoadEnd::LOST, 4000);
    s.run1(RoadEnd::LOST, 4200); // the same gap, not fixed yet
    s.run1(RoadEnd::FINISH, 9000);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::LOST, 7000); // a new repair starts from nothing: not further than an old gap
    s.run1(RoadEnd::FINISH, 9000);
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 1 && s.count(FeedbackKind::ROAD_ASK) == 1);
    s.answer(false);
    s.run1(RoadEnd::LOST, 4000);
    s.run1(RoadEnd::LOST, 7000); // further: the second gap
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::FINISH, 9000);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.count(FeedbackKind::ROAD_ASK) == 2);
    s.answer(true);
    s.wait(200);
    CHECK(s.run.phase() == Phase::COMPLETED && s.best(MissionId::M4_4) == 3);
}

void toll_gate()
{
    RoadSim s;
    s.open(MissionId::M4_7);
    s.run1(RoadEnd::BLOCKED, 4000, 1, 90, 1);
    s.run1(RoadEnd::LOST, 3000); // the trip broke off: the toll and its curve are gone
    s.run1(RoadEnd::FINISH, 6000, 1, 90, 2);
    CHECK(s.count(FeedbackKind::ROAD_BLOCK) == 1 && s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::BLOCKED, 4000, 1, 90, 1);
    s.run1(RoadEnd::FINISH, 1500, 1, 90, 1); // short after the gate, but one trip
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 2 && s.lastArg(FeedbackKind::ROAD_FINISH) == 5);
    CHECK(s.run.phase() == Phase::RUNNING);
    // all three in one trip: 1 curve before, 2 after
    RoadSim u;
    u.open(MissionId::M4_7);
    u.run1(RoadEnd::BLOCKED, 4000, 1, 90, 1);
    u.run1(RoadEnd::FINISH, 6000, 1, 180, 2);
    CHECK(u.run.phase() == Phase::COMPLETED && u.best(MissionId::M4_7) == 3);
}

void my_road_trip()
{
    RoadSim s;
    s.open(MissionId::M4_7);
    CHECK(progression::isCheckride(MissionId::M4_7));
    s.run1(RoadEnd::LOST, 6000, 1, 90, 1);
    CHECK(s.count(FeedbackKind::ROAD_STARS) == 0 && s.count(FeedbackKind::ROAD_TRY) == 1);
    s.run1(RoadEnd::FINISH, 9000, 1, 90, 2);
    CHECK(s.lastArg(FeedbackKind::ROAD_STARS) == 1);
    s.run1(RoadEnd::FINISH, 12000, 1, 180, 3);
    CHECK(s.run.phase() == Phase::RUNNING && s.lastArg(FeedbackKind::ROAD_STARS) == 2);
    s.leave(); // the first and the bonus star are saved
    CHECK(s.run.phase() == Phase::COMPLETED);
    CHECK(s.store.kids[101].evidence[21] == (OBJECTIVE_COMPLETION | OBJECTIVE_BONUS));
    RoadSim t; // the toll gate after the bonus
    t.open(MissionId::M4_7);
    t.run1(RoadEnd::FINISH, 12000, 1, 180, 3);
    CHECK(t.run.phase() == Phase::RUNNING);
    t.run1(RoadEnd::BLOCKED, 4000);
    t.run1(RoadEnd::FINISH, 6000);
    CHECK(t.run.phase() == Phase::COMPLETED && t.best(MissionId::M4_7) == 3);
}

void hints_leave_and_switch()
{
    RoadSim s;
    s.open(MissionId::M4_3);
    s.wait(21000);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1);
    s.leave(); // nothing won: nothing saved
    CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
    RoadSim u;
    u.open(MissionId::M4_2);
    u.start();
    u.follow(2000, 90);
    u.prof.active_ = 1; // a child switch during play cancels
    u.wait(40);
    CHECK(u.run.phase() == Phase::CANCELLED && u.store.commits == 0);
}
} // namespace

void run_adventure4_tests()
{
    follow_the_line();
    follow_needs_the_lost_check();
    round_and_round();
    start_line();
    build_a_road();
    road_repair();
    too_fast();
    too_fast_medium_also_fails();
    too_fast_fast_first();
    too_fast_step_by_step();
    twisty_turn();
    roadblock();
    both_ways_round();
    bend_the_road();
    double_trouble();
    toll_gate();
    my_road_trip();
    hints_leave_and_switch();
}
