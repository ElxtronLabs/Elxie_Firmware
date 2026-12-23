// Adventure 1 (Hello, ELXIE!): Missions 1.1 Zoom Zoom, 1.2 Go & Stop, 1.3 Park in the Garage, 1.4 Special Delivery.
#include "test_common.h"
#include "adventure1/Adventure1Config.h"

static void happy_path()
{
    Sim s;
    s.store.pendingCalls = 40; // about 0.8 s of waiting at 20 ms per step
    CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
    CHECK(s.run.phase() == Phase::PREPARING);
    s.tick(0, 0);
    CHECK(s.count(FeedbackKind::INVITE) == 1 && !s.last.manualDriveAllowed);
    s.hold(1200, 0, 0);
    CHECK(s.run.phase() == Phase::RUNNING && s.last.manualDriveAllowed);
    CHECK(s.count(FeedbackKind::INVITE) == 1); // given once
    s.hold(400, 150, 150);
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 1);
    s.hold(400, -150, -150); s.hold(400, -150, 150); s.hold(400, 150, -150);
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 4 && s.run.phase() == Phase::RUNNING);
    s.hold(400, 0, 0);
    // all five done: waiting for the commit, no success yet, nothing stored yet, driving stopped
    CHECK(s.run.phase() == Phase::EVALUATING && s.count(FeedbackKind::ACTION_SEEN) == 5);
    CHECK(s.count(FeedbackKind::CELEBRATE) == 0 && s.last.stopMotion && !s.last.manualDriveAllowed);
    CHECK(s.store.awards(101, MissionId::M1_1) == 0);
    s.hold(1000, 0, 0);
    CHECK(s.run.phase() == Phase::COMPLETED && s.count(FeedbackKind::CELEBRATE) == 1);
    CHECK(s.last.stars == 1 && s.store.kids[101].best[0] == 1 && s.store.awards(101, MissionId::M1_1) == 1);
    CHECK(s.store.kids[101].evidence[0] == Mission11ZoomZoom::EVIDENCE_BASE);
    // nothing more happens, nothing is committed twice
    const int c = s.store.commits;
    s.hold(500, 0, 0);
    CHECK(s.store.commits == c && s.store.awards(101, MissionId::M1_1) == 1);
    // the other child has nothing
    CHECK(s.store.kids[102].best[0] == 0 && s.store.kids[102].applied.empty());
}

static void actions_must_be_real()
{
    Sim s; s.intro();
    s.hold(200, 150, 150); s.hold(100, 0, 0);           // a tap shorter than the hold time
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 0);
    s.hold(2000, 40, 40);                               // too gentle
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 0);
    s.hold(2000, 0, 0);                                 // resting before any movement is not a stop
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 0);
    s.hold(400, 150, 150);
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 1);
    s.hold(400, 150, 150);                              // the same action again adds nothing
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 1);
    s.hold(400, 0, 0);                                  // stop after moving counts (but needs the rest)
    CHECK(s.count(FeedbackKind::ACTION_SEEN) == 2);
    // a forward drive with a gentle turn is still forward; a hard curve is a turn
    CHECK(classifyMotion(100, 140) == Motion::FORWARD);
    CHECK(classifyMotion(20, 178) == Motion::LEFT);
    CHECK(classifyMotion(178, 20) == Motion::RIGHT);
    CHECK(classifyMotion(-100, -100) == Motion::BACKWARD);
    CHECK(classifyMotion(3, -4) == Motion::REST);
    CHECK(classifyMotion(60, 60) == Motion::OTHER);
}

static void missing_action_hints()
{
    Sim s; s.intro();
    s.hold(400, 150, 150); s.hold(400, 0, 0);           // forward and stop; backward is the first missing
    const int seen = s.count(FeedbackKind::ACTION_SEEN);
    CHECK(seen == 2);
    s.hold(19000, 0, 0);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 0);      // ELXIE waits first
    s.hold(2000, 0, 0);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1 && s.count(FeedbackKind::HINT_EXAMPLE) == 0);
    for (auto &f : s.log) if (f.kind == FeedbackKind::HINT_NUDGE) CHECK(f.arg == Mission11ZoomZoom::BACKWARD);
    s.hold(21000, 0, 0);
    CHECK(s.count(FeedbackKind::HINT_EXAMPLE) == 1 && s.count(FeedbackKind::HINT_NUDGE) == 1);
    s.hold(30000, 0, 0);
    CHECK(s.count(FeedbackKind::HINT_EXAMPLE) == 1);    // once
    CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
    // progress starts the ladder again
    s.hold(400, -150, -150);
    s.hold(21000, 0, 0);
    CHECK(s.count(FeedbackKind::HINT_NUDGE) == 2);
}

static void spin_bonus()
{
    {   // a full spin on the spot (180 deg/s for 2.2 s = 396 deg) before the five actions: completion and bonus
        Sim s; s.intro();
        s.hold(2200, -150, 150, 180, true);
        s.hold(400, 150, 150); s.hold(400, -150, -150); s.hold(400, 150, -150); s.hold(400, 0, 0);
        s.hold(400, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2 && s.store.kids[101].best[0] == 2);
        CHECK(s.store.kids[101].evidence[0] == (Mission11ZoomZoom::EVIDENCE_BASE | Mission11ZoomZoom::EVIDENCE_SPIN));
    }
    {   // half a turn is not a spin
        Sim s; s.intro();
        s.hold(1000, -150, 150, 180, true);
        s.hold(400, 0, 0); s.fiveActions(); s.hold(200, 0, 0);
        CHECK(s.last.stars == 1);
    }
    {   // a spin broken up by driving away does not add up; neither without a gyro reading
        Sim s; s.intro();
        s.hold(1000, -150, 150, 180, true); s.hold(500, 150, 150); s.hold(1000, -150, 150, 180, true);
        s.hold(2400, -150, 150, 180, false);
        s.hold(400, 150, 150); s.hold(400, -150, -150); s.hold(400, 150, -150); s.hold(400, 0, 0); s.hold(200, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
    }
    {   // spinning the other way round counts the same, and a reversal starts the count again
        Sim s; s.intro();
        s.hold(1000, 150, -150, -180, true); s.hold(1000, -150, 150, 180, true);
        s.hold(400, 0, 0); s.fiveActions(); s.hold(200, 0, 0);
        CHECK(s.last.stars == 1);
        Sim t; t.intro();
        t.hold(2200, 150, -150, -180, true);
        t.hold(400, 0, 0); t.fiveActions(); t.hold(200, 0, 0);
        CHECK(t.last.stars == 2);
    }
}


// Seed only the earlier missions so each exercise can test a later mission in isolation.
static void introWithPrerequisites(Sim& sim, MissionId mission)
{
    const uint8_t earlierMissions = static_cast<uint8_t>(mission) - 1;
    for (uint8_t i = 0; i < earlierMissions; ++i) sim.store.kids[101].best[i] = 1;
    sim.intro(mission);
}

// ---- Mission 1.2: a scripted child that reacts to the signals
enum class B { PERFECT, NO_GO, LATE_GO, SLOW_STOP, NEVER_STOP, CREEP, FLICKER };
struct Bot
{
    std::vector<B> script;
    size_t round = 0;
    enum { IDLE, GO, STOP } mode = IDLE;
    Ms sigT = 0;
    B cur = B::PERFECT;
    size_t seen = 0;
    int16_t out(Ms now) const
    {
        const Ms t = now - sigT;
        if (mode == GO)
        {
            switch (cur)
            {
            case B::NO_GO: return 0;
            case B::LATE_GO: return t >= 2000 ? 150 : 0;
            case B::FLICKER: return (t / 200) % 2 == 0 ? 150 : 0;
            default: return t >= 400 ? 150 : 0;
            }
        }
        if (mode == STOP)
        {
            switch (cur)
            {
            case B::SLOW_STOP: return t >= 1500 ? 0 : 150;
            case B::NEVER_STOP: return 150;
            case B::CREEP: return 40;
            default: return t >= 300 ? 0 : 150;
            }
        }
        return 0;
    }
    void react(Sim &s)
    {
        for (; seen < s.log.size(); seen++)
        {
            const FeedbackKind k = s.log[seen].kind;
            if (k == FeedbackKind::SIGNAL_GO) { mode = GO; sigT = s.now; cur = round < script.size() ? script[round] : B::PERFECT; round++; }
            else if (k == FeedbackKind::SIGNAL_STOP) { mode = STOP; sigT = s.now; }
            else if (k == FeedbackKind::ROUND_CLEAN || k == FeedbackKind::ROUND_MISS_GO || k == FeedbackKind::ROUND_MISS_STOP) mode = IDLE;
        }
    }
};
static bool isResult(FeedbackKind k) { return k == FeedbackKind::ROUND_CLEAN || k == FeedbackKind::ROUND_MISS_GO || k == FeedbackKind::ROUND_MISS_STOP; }
static void play12(Sim &s, Bot &b, int maxMs, bool stopAtFirstResult = false)
{
    for (int t = 0; t < maxMs && s.run.phase() != Phase::COMPLETED && s.run.phase() != Phase::FAILED; t += 20)
    {
        const int16_t o = b.out(s.now + 20);
        s.tick(o, o);
        b.react(s);
        if (stopAtFirstResult)
            for (auto &f : s.log) if (isResult(f.kind)) return;
    }
}
static FeedbackKind firstResult12(B behaviour)
{
    Sim s; introWithPrerequisites(s, MissionId::M1_2);
    Bot b; b.script = {behaviour};
    play12(s, b, 40000, true);
    for (auto &f : s.log) if (isResult(f.kind)) return f.kind;
    return FeedbackKind::INVITE;
}

static void go_and_stop()
{
    {   // a perfect child: five clean rounds, the streak bonus, and only then the stars
        Sim s; s.store.pendingCalls = 30; introWithPrerequisites(s, MissionId::M1_2);
        Bot b;
        play12(s, b, 200000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
        CHECK(s.count(FeedbackKind::SIGNAL_GO) == 5 && s.count(FeedbackKind::SIGNAL_STOP) == 5 && s.count(FeedbackKind::ROUND_CLEAN) == 5);
        CHECK(s.store.kids[101].best[1] == 2 && s.store.awards(101, MissionId::M1_2) == 1);
        CHECK(s.store.kids[101].evidence[1] == (Mission12GoStop::EVIDENCE_BASE | Mission12GoStop::EVIDENCE_STREAK));
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
        // the five clean rounds were counted 1..5
        int expect = 1;
        for (auto &f : s.log) if (f.kind == FeedbackKind::ROUND_CLEAN) CHECK(f.arg == expect++);
    }
    {   // misses never end the game: a missed round is played again; no streak of three = one star
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        Bot b; b.script = {B::PERFECT, B::NO_GO, B::PERFECT, B::PERFECT, B::NEVER_STOP, B::PERFECT, B::PERFECT};
        play12(s, b, 400000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
        CHECK(s.count(FeedbackKind::ROUND_CLEAN) == 5 && s.count(FeedbackKind::ROUND_MISS_GO) == 1 && s.count(FeedbackKind::ROUND_MISS_STOP) == 1);
        CHECK(s.store.kids[101].evidence[1] == Mission12GoStop::EVIDENCE_BASE);
    }
    {   // a streak of three anywhere earns the bonus, even after an early miss
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        Bot b; b.script = {B::NO_GO, B::PERFECT, B::PERFECT, B::PERFECT, B::PERFECT, B::PERFECT};
        play12(s, b, 400000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
    }
    // each way of missing is told apart
    CHECK(firstResult12(B::NO_GO) == FeedbackKind::ROUND_MISS_GO);
    CHECK(firstResult12(B::LATE_GO) == FeedbackKind::ROUND_MISS_GO);     // began after the reaction time
    CHECK(firstResult12(B::FLICKER) == FeedbackKind::ROUND_MISS_GO);     // taps, never a sustained drive
    CHECK(firstResult12(B::SLOW_STOP) == FeedbackKind::ROUND_MISS_STOP); // still rolling after the grace time
    CHECK(firstResult12(B::NEVER_STOP) == FeedbackKind::ROUND_MISS_STOP);
    CHECK(firstResult12(B::CREEP) == FeedbackKind::ROUND_MISS_STOP);     // a slow creep is not stopped
    CHECK(firstResult12(B::PERFECT) == FeedbackKind::ROUND_CLEAN);
    {   // after two misses in a row ELXIE nudges (about the right thing), and again after four
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        Bot b; b.script = {B::NO_GO, B::NO_GO, B::NO_GO, B::NO_GO, B::PERFECT};
        for (int t = 0; t < 300000 && s.count(FeedbackKind::ROUND_CLEAN) < 1; t += 20) { const int16_t o = b.out(s.now + 20); s.tick(o, o); b.react(s); }
        CHECK(s.count(FeedbackKind::ROUND_MISS_GO) == 4 && s.count(FeedbackKind::HINT_NUDGE) == 2);
        for (auto &f : s.log) if (f.kind == FeedbackKind::HINT_NUDGE) CHECK(f.arg == Mission12GoStop::HINT_GO);
    }
    {   // signal lengths stay inside their limits; the same attempt repeats exactly
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        Bot b;
        play12(s, b, 200000);
        Ms goAt = 0, stopAt = 0;
        int checked = 0;
        for (size_t i = 0; i < s.log.size(); i++)
        {
            if (s.log[i].kind == FeedbackKind::SIGNAL_GO) { if (stopAt) { const Ms gap = s.logT[i] - stopAt; CHECK(gap >= 2500 + 1500 && gap <= 4000 + 1500 + 60); checked++; } goAt = s.logT[i]; }
            if (s.log[i].kind == FeedbackKind::SIGNAL_STOP) { const Ms d = s.logT[i] - goAt; CHECK(d >= 3000 && d <= 5000 + 60); checked++; stopAt = s.logT[i]; }
        }
        CHECK(checked >= 8);
        Sim t; introWithPrerequisites(t, MissionId::M1_2);
        Bot c;
        play12(t, c, 200000);
        CHECK(t.log.size() == s.log.size() && t.logT == s.logT);   // same attempt id, same schedule
    }
    {   // the remote may drive through every part of a round; cancelling leaves nothing behind
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        CHECK(s.last.manualDriveAllowed);
        Bot b;
        for (int t = 0; t < 6000; t += 20) { const int16_t o = b.out(s.now + 20); s.tick(o, o); b.react(s); CHECK(s.last.manualDriveAllowed); }
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion);
        s.hold(2000, 0, 0);
        CHECK(s.store.commits == 0);
    }
    {   // the other child switching in mid-round cancels it as in 1.1
        Sim s; introWithPrerequisites(s, MissionId::M1_2);
        Bot b;
        for (int t = 0; t < 4000; t += 20) { const int16_t o = b.out(s.now + 20); s.tick(o, o); b.react(s); }
        s.prof.active_ = 1;
        s.tick(0, 0);
        CHECK(s.run.phase() == Phase::CANCELLED && s.store.commits == 0);
    }
}


// ---- Mission 1.3 Park in the Garage
static void park_in(Sim &s, int ms, int16_t from, int16_t to, int16_t out = 120)
{   // drive forward while the wall reading falls from -> to
    const int n = ms / 20;
    for (int i = 0; i < n; i++) { s.dist = (int16_t)(from + (to - from) * i / (n ? n : 1)); s.tick(out, out); }
}
static void park_stop(Sim &s, int16_t at, int ms) { s.dist = at; s.hold(ms, 0, 0); }
static void park_leave(Sim &s, int16_t from = 10, int16_t to = 40)
{   // reverse out of the garage
    const int n = 40;
    for (int i = 0; i < n; i++) { s.dist = (int16_t)(from + (to - from) * i / n); s.tick(-120, -120); }
    s.dist = to; s.hold(600, 0, 0);
}
static void parking()
{
    const int H = (int)cfg::PARK_HOLD_MS; // the hold time of a park
    {   // a gentle park: one star, only after the bonus window closes; nothing before the commit
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        CHECK(s.last.obstacleStopCm == Mission13Park().obstacleStopCm() && s.last.obstacleStopCm == cfg::PARK_STOP_CM);
        park_in(s, 1500, 40, 10);
        park_stop(s, 10, H - 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);          // not held long enough yet
        park_stop(s, 10, 600);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        for (auto &f : s.log) if (f.kind == FeedbackKind::PARK_OK) CHECK(f.arg == 1);
        s.hold(14000, 0, 0);                                  // waiting to see whether the child goes again
        CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        s.hold(1500, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1 && s.store.kids[101].best[2] == 1);
        CHECK(s.store.kids[101].evidence[2] == Mission13Park::EVIDENCE_BASE && s.store.awards(101, MissionId::M1_3) == 1);
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
    }
    {   // park twice: completion and bonus, and the second park needs a real drive out and back in
        Sim s; s.store.pendingCalls = 10; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, H + 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        park_stop(s, 10, 3000);                               // staying put is not a second park
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        s.dist = 10; s.bump = true; s.hold(1000, 120, 120);   // pushing on after parking: the park stands, no scolding
        s.bump = false; s.hold(500, 0, 0);
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 0);
        park_leave(s);
        CHECK(s.run.phase() == Phase::RUNNING);
        park_in(s, 1500, 40, 9); park_stop(s, 9, H + 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 2);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
        CHECK(s.store.kids[101].evidence[2] == (Mission13Park::EVIDENCE_BASE | Mission13Park::EVIDENCE_TWICE));
        CHECK(s.store.awards(101, MissionId::M1_3) == 1);
    }
    {   // leaving but never parking again: one star when the second window closes
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, H + 300);
        park_leave(s);
        s.dist = 40; s.hold(44000, 0, 0);
        CHECK(s.run.phase() == Phase::RUNNING);
        s.hold(1500, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
    }
    {   // a bump spoils the park; backing out and parking gently is fine; no game over
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 40, 12);
        s.dist = 8; s.bump = true; s.tick(120, 120); s.bump = false;
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 1);
        park_stop(s, 8, 3000);                                // stopped in the zone, but it bumped
        CHECK(s.count(FeedbackKind::PARK_OK) == 0 && s.run.phase() == Phase::RUNNING);
        park_leave(s, 8, 40);
        park_in(s, 1500, 40, 10); park_stop(s, 10, H + 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1 && s.count(FeedbackKind::PARK_BUMP) == 1);
    }
    {   // the start-up jolt, a stop jolt and a bump with no wall near are not bumps
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        s.dist = 15; s.bump = true; s.tick(120, 120); s.tick(120, 120);   // just started driving, wall near
        s.bump = false; s.hold(1000, 120, 120);
        s.bump = true; s.dist = 60; s.tick(120, 120); s.bump = false;      // far from any wall
        s.dist = 10; s.bump = true; s.tick(0, 0); s.bump = false;          // the jolt of stopping
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 0);
    }
    {   // strip cue: slow green far away, faster nearer, solid once parked, yellow past the zone
        auto lastLight = [](Sim &x) { int v = -1; for (auto &f : x.log) if (f.kind == FeedbackKind::DRIVE_LIGHT) v = f.arg; return v; };
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        s.dist = 80; s.hold(100, 120, 120);
        CHECK(lastLight(s) == 0);
        s.dist = 40; s.hold(100, 120, 120);
        const int mid = lastLight(s);
        s.dist = 20; s.hold(100, 120, 120);
        CHECK(mid > 0 && lastLight(s) > mid && lastLight(s) <= LIGHT_FLASH_MAX);
        s.dist = 10; s.hold(100, 120, 120);
        CHECK(lastLight(s) == LIGHT_FLASH_MAX);   // in the zone, hold not finished: still flashing
        s.hold(H + 300, 0, 0);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1 && lastLight(s) == LIGHT_SOLID);
        s.dist = 3; s.hold(100, 120, 120);
        CHECK(lastLight(s) == LIGHT_YELLOW);
        s.dist = 70; s.hold(100, -120, -120);
        CHECK(lastLight(s) == 0);
    }
    {   // being stopped near a wall without having driven in is not a park
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_stop(s, 10, 5000);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_in(s, 200, 10, 10);                               // a tap forward, not a drive
        park_stop(s, 10, 2000);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
    }
    {   // zone edges: too far and too close are not parked
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 40, 20); park_stop(s, 20, 3000);      // too far
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_in(s, 600, 20, 11); park_stop(s, 11, H + 300);        // just outside the far edge: not parked
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_in(s, 200, 11, 10); park_stop(s, 10, H + 300);        // far edge: in
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        Sim t; introWithPrerequisites(t, MissionId::M1_3);
        park_in(t, 1000, 40, 5); park_stop(t, 4, 1000);        // too close
        CHECK(t.count(FeedbackKind::PARK_OK) == 0);
        park_stop(t, 4, 1000);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);         // kindly: back up a little
        for (auto &f : t.log) if (f.kind == FeedbackKind::HINT_NUDGE) CHECK(f.arg == Mission13Park::HINT_BACK_UP);
        park_stop(t, 4, 3000);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);         // only once
        park_leave(t, 4, 10);                                  // backs up a little: now in the zone
        park_stop(t, 10, H + 300);
        CHECK(t.count(FeedbackKind::PARK_OK) == 1);
    }
    {   // sensor trouble: short dropouts are tolerated, a long one restarts the hold, stale readings never park
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1500, 40, 10);
        s.dist = 10; s.hold(H - 600, 0, 0);
        s.dist = -1; s.hold(200, 0, 0);
        s.dist = 10; s.hold(600, 0, 0);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        Sim t; introWithPrerequisites(t, MissionId::M1_3);
        park_in(t, 1500, 40, 10);
        t.dist = 10; t.hold(300, 0, 0);
        t.dist = -1; t.hold(600, 0, 0);
        CHECK(t.count(FeedbackKind::PARK_OK) == 0);
        Sim w; introWithPrerequisites(w, MissionId::M1_3);                       // after a long dropout the hold starts again
        park_in(w, 1500, 40, 10);
        w.dist = 10; w.hold(300, 0, 0);
        w.dist = -1; w.hold(600, 0, 0);
        w.dist = 10; w.hold(200, 0, 0);
        CHECK(w.count(FeedbackKind::PARK_OK) == 0);
        w.hold(H, 0, 0);
        CHECK(w.count(FeedbackKind::PARK_OK) == 1);
        Sim u; introWithPrerequisites(u, MissionId::M1_3);
        park_in(u, 1500, 40, 10);
        u.dist = -1; u.hold(5000, 0, 0);                       // no echo at all: never a park
        CHECK(u.count(FeedbackKind::PARK_OK) == 0);
    }
    {   // moving again during the hold restarts it
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1500, 40, 10);
        park_stop(s, 10, 400);
        park_in(s, 100, 10, 9);
        park_stop(s, 9, 400);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_stop(s, 9, H);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
    }
    {   // help: nudge at 20 s, example at 40 s, never the answer; progress restarts the ladder
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        s.dist = 50; s.hold(19000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 0);
        s.hold(2000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1 && s.count(FeedbackKind::HINT_EXAMPLE) == 0);
        s.hold(20000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_EXAMPLE) == 1 && s.run.phase() == Phase::RUNNING);
        park_in(s, 500, 50, 40);                               // the child tries: restart
        s.dist = 40; s.hold(21000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 2);
    }
    {   // cancel and child switch leave nothing, even after a clean park
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, H + 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion && r.obstacleStopCm == 0);
        s.hold(20000, 0, 0);
        CHECK(s.store.commits == 0);
        Sim t; introWithPrerequisites(t, MissionId::M1_3);
        park_in(t, 1500, 40, 10); park_stop(t, 10, H + 300);
        t.prof.active_ = 1; t.tick(0, 0);
        CHECK(t.run.phase() == Phase::CANCELLED && t.store.commits == 0);
    }
    {   // The closer collision stop is only asked for while running.
        Sim s;
        s.store.kids[101].best[0] = 1; s.store.kids[101].best[1] = 1;
        CHECK(s.run.startAttempt(MissionId::M1_3, s.now) == MissionRunner::BeginResult::OK);
        s.tick(0, 0);
        CHECK(s.last.obstacleStopCm == 0);                     // introduction: Free Ride values
        s.hold(1200, 0, 0);
        CHECK(s.last.obstacleStopCm == cfg::PARK_STOP_CM && s.last.obstacleClearCm == cfg::PARK_CLEAR_CM);
        Sim t; t.intro(MissionId::M1_1);
        CHECK(t.last.obstacleStopCm == 0);                     // other missions keep the Free Ride stop
    }
}

// ---- Mission 1.4 Special Delivery
// At output 150 the assumed speed is 150/255 * 300 mm/s = 176 mm/s: 60 cm is about 3.4 s.
static void d_roll(Sim &s, int ms, int16_t out = 150) { s.hold(ms, out, out); }
static void d_ease(Sim &s, int from, int ms)   // ease off linearly to rest over ms
{
    const int n = ms / 20;
    for (int i = 1; i <= n; i++) { const int16_t o = (int16_t)(from * (n - i) / n); s.tick(o, o); }
}
static void d_rest(Sim &s, int ms = 600) { s.hold(ms, 0, 0); }
static int count14(Sim &s, FeedbackKind k, uint8_t arg) { int n = 0; for (auto &f : s.log) if (f.kind == k && f.arg == arg) n++; return n; }
static void delivery()
{
    CHECK(Mission14Delivery::distanceMm(255LL * 1000) == 300);   // full output for a second = 30 cm
    {   // a gentle stop in the window: completion and bonus, only after the commit
        Sim s; s.store.pendingCalls = 10; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 3000); d_ease(s, 150, 600); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_OK) == 1 && count14(s, FeedbackKind::DELIVERY_OK, 1) == 1);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
        CHECK(s.store.kids[101].best[3] == 2 && s.store.awards(101, MissionId::M1_4) == 1);
        CHECK(s.store.kids[101].evidence[3] == (Mission14Delivery::EVIDENCE_BASE | Mission14Delivery::EVIDENCE_GENTLE));
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
        CHECK(s.last.obstacleStopCm == 0);                      // normal Free Ride collision stop
    }
    {   // strip cue (output 150 is about 176 mm/s): slow green, faster towards 400 mm, fastest in the window, yellow past it
        auto lastLight = [](Sim &x) { int v = -1; for (auto &f : x.log) if (f.kind == FeedbackKind::DRIVE_LIGHT) v = f.arg; return v; };
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_rest(s, 100);
        CHECK(lastLight(s) == 0);
        d_roll(s, 500);
        const int early = lastLight(s);
        d_roll(s, 1000);
        CHECK(early >= 0 && lastLight(s) > early && lastLight(s) < LIGHT_FLASH_MAX);
        d_roll(s, 1500);
        CHECK(lastLight(s) == LIGHT_FLASH_MAX);                // about 530 mm: in the window
        d_roll(s, 2000);
        CHECK(lastLight(s) == LIGHT_YELLOW);                   // about 880 mm: past it
        d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_LONG) == 1 && lastLight(s) == LIGHT_YELLOW);
        d_roll(s, 100);
        CHECK(lastLight(s) == 0);                              // a new drive starts slow again
    }
    {   // a hard stop in the window still delivers, one star, and says how to do better
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 3400); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
        CHECK(count14(s, FeedbackKind::DELIVERY_OK, 0) == 1);
        CHECK(s.store.kids[101].evidence[3] == Mission14Delivery::EVIDENCE_BASE);
    }
    {   // the gentleness boundary: about 300 ms of easing from 150 is the limit
        Sim a; introWithPrerequisites(a, MissionId::M1_4); d_roll(a, 3200); d_ease(a, 150, 100); d_rest(a);
        CHECK(a.last.stars == 1);
        Sim b; introWithPrerequisites(b, MissionId::M1_4); d_roll(b, 3000); d_ease(b, 150, 200); d_rest(b);
        CHECK(b.last.stars == 1);
        Sim c; introWithPrerequisites(c, MissionId::M1_4); d_roll(c, 3000); d_ease(c, 150, 500); d_rest(c);
        CHECK(c.last.stars == 2);
    }
    {   // the ramp is timed from 80 % of the cruise level: 360 ms of easing from 150 is exactly the limit
        Sim s; introWithPrerequisites(s, MissionId::M1_4); d_roll(s, 3000); d_ease(s, 150, 360); d_rest(s);
        CHECK(s.last.stars == 2);
        // a two-step stop (hard drop to a creep, then off) is judged on the whole slowing from 80 %
        Sim t; introWithPrerequisites(t, MissionId::M1_4); d_roll(t, 3000); d_roll(t, 400, 40); d_rest(t);
        CHECK(t.last.stars == 2);
        // a hard stop to rest from a creep after reversing is not gentle: forward 90 cm, back 25 cm, then off
        Sim u; introWithPrerequisites(u, MissionId::M1_4); d_roll(u, 5100); d_roll(u, 1400, -150); d_rest(u);
        CHECK(u.run.phase() == Phase::COMPLETED && u.last.stars == 1);
    }
    {   // a slow cruise and a short stop is gentle: the limit is a rate, not a time
        Sim s; introWithPrerequisites(s, MissionId::M1_4); d_roll(s, 5200, 100); d_ease(s, 100, 300); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
        Sim t; introWithPrerequisites(t, MissionId::M1_4); d_roll(t, 5200, 100); d_ease(t, 100, 100); d_rest(t);
        CHECK(t.run.phase() == Phase::COMPLETED && t.last.stars == 1);
    }
    {   // easing off early, then a hard stop from a creep, is judged on the last second
        Sim s; introWithPrerequisites(s, MissionId::M1_4); d_roll(s, 1500, 200); d_ease(s, 200, 1000); d_roll(s, 1000, 150); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
    }
    {   // too short, too long: told apart, nothing awarded, played again; then a good one counts
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 1000); d_rest(s);                             // about 18 cm, before the Happy lights
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        d_roll(s, 5500); d_rest(s);                             // about 97 cm
        CHECK(s.count(FeedbackKind::DELIVERY_LONG) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        d_roll(s, 3400); d_ease(s, 150, 600); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2 && s.count(FeedbackKind::DELIVERY_OK) == 1);
    }
    {   // window edges (40 and 80 cm at output 150: 2.27 s and 4.55 s)
        // the near edge at output 70 (82 mm/s: 4.86 s), so that the Happy lights' response time is over
        Sim a; introWithPrerequisites(a, MissionId::M1_4); d_roll(a, 4760, 70); d_rest(a);
        CHECK(a.count(FeedbackKind::DELIVERY_SHORT) == 1);
        Sim b; introWithPrerequisites(b, MissionId::M1_4); d_roll(b, 4960, 70); d_rest(b);
        CHECK(b.count(FeedbackKind::DELIVERY_OK) == 1);
        Sim c; introWithPrerequisites(c, MissionId::M1_4); d_roll(c, 4400); d_rest(c);
        CHECK(c.count(FeedbackKind::DELIVERY_OK) == 1);
        Sim d; introWithPrerequisites(d, MissionId::M1_4); d_roll(d, 4700); d_rest(d);
        CHECK(d.count(FeedbackKind::DELIVERY_LONG) == 1);
    }
    {   // taps are ignored, turning on the spot and backing up are not distance
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 300); d_rest(s);
        s.hold(1500, -150, 150); d_rest(s);
        d_roll(s, 3000, -150); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) + s.count(FeedbackKind::DELIVERY_LONG) + s.count(FeedbackKind::DELIVERY_OK) == 0);
        d_roll(s, 3400); d_ease(s, 150, 600); d_rest(s);       // a real drive still counts from zero
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 2);
    }
    {   // reversing during a drive takes distance back
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 3400); d_roll(s, 1700, -150); d_rest(s);      // 60 cm forward, 30 cm back: 30 cm net
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.count(FeedbackKind::DELIVERY_OK) == 0);
    }
    {   // a short pause is not a stop: the drive goes on; a real stop ends it
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 1500); d_rest(s, 200); d_roll(s, 1900); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 0 && s.count(FeedbackKind::DELIVERY_OK) == 1);
    }
    {   // a stalled loop does not invent distance
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 500); s.now += 60000; d_roll(s, 400); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) + s.count(FeedbackKind::DELIVERY_OK) + s.count(FeedbackKind::DELIVERY_LONG) == 1);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.count(FeedbackKind::DELIVERY_CUE) == 0);
    }
    {   // help: nudge at 20 s, example at 40 s, never the answer; driving restarts the ladder
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        s.hold(19000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 0);
        s.hold(2000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 1 && s.count(FeedbackKind::HINT_EXAMPLE) == 0);
        s.hold(20000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_EXAMPLE) == 1 && s.run.phase() == Phase::RUNNING);
        d_roll(s, 300); d_rest(s);
        s.hold(21000, 0, 0);
        CHECK(s.count(FeedbackKind::HINT_NUDGE) == 2);
        // a verdict (here "too far") is progress too: the ladder starts over from it
        Sim t; introWithPrerequisites(t, MissionId::M1_4); d_roll(t, 5500); d_rest(t);
        CHECK(t.count(FeedbackKind::DELIVERY_LONG) == 1);
        t.hold(19000, 0, 0);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 0);
        t.hold(2000, 0, 0);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);
    }
    {   // Completing the last remaining mission opens Adventure 2; cancel and a child switch leave nothing
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 2000);
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion);
        s.hold(2000, 0, 0);
        CHECK(s.store.commits == 0);
        Sim t; introWithPrerequisites(t, MissionId::M1_4);
        d_roll(t, 3000); t.prof.active_ = 1; t.tick(0, 0);
        CHECK(t.run.phase() == Phase::CANCELLED && t.store.commits == 0);
        Sim u; introWithPrerequisites(u, MissionId::M1_4); d_roll(u, 3400); d_rest(u);
        ProgressView v; u.store.read(101, 1, v);
        CHECK(progression::unlocked(MissionId::M2_1, v.bestStars));
    }
}


// ---- the second star of each mission, and the three stars over several attempts
static const uint8_t DONE = OBJECTIVE_COMPLETION, OTHER = OBJECTIVE_ANOTHER, BONUS = OBJECTIVE_BONUS;
static uint8_t marks(Sim &s, MissionId m) { return s.store.kids[s.prof.ids[s.prof.active_]].evidence[(uint8_t)m - 1]; }
static uint8_t stars(Sim &s, MissionId m) { return s.store.kids[s.prof.ids[s.prof.active_]].best[(uint8_t)m - 1]; }

static void zoom_opening()
{
    auto turnsAndStop = [](Sim &s) { s.hold(400, -150, 150); s.hold(400, 150, -150); s.hold(400, 0, 0); s.hold(100, 0, 0); };
    auto forwardFirst = [&](Sim &s) { s.intro(); s.hold(400, 150, 150); s.hold(400, -150, -150); turnsAndStop(s); };
    auto backwardFirst = [&](Sim &s, bool spin) {
        s.intro(); s.hold(400, -150, -150);
        if (spin) s.hold(2200, -150, 150, 180, true);
        s.hold(400, 150, 150); turnsAndStop(s);
    };
    Sim s;
    forwardFirst(s);
    CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_1) == DONE); // nothing to differ from yet
    forwardFirst(s);
    CHECK(marks(s, MissionId::M1_1) == DONE && stars(s, MissionId::M1_1) == 1);    // the same opening adds nothing
    // a cancelled run is not a first successful run and changes nothing
    s.intro(); s.hold(400, -150, -150); s.run.cancel(s.now);
    CHECK(s.store.kids[101].memory[0] == Mission11ZoomZoom::FORWARD + 1);
    backwardFirst(s, false);
    CHECK(marks(s, MissionId::M1_1) == (DONE | OTHER) && stars(s, MissionId::M1_1) == 2 && s.last.stars == 2);
    // always compared with the original run, not the latest one
    CHECK(s.store.kids[101].memory[0] == Mission11ZoomZoom::FORWARD + 1);
    backwardFirst(s, true);
    CHECK(marks(s, MissionId::M1_1) == OBJECTIVE_MASK && stars(s, MissionId::M1_1) == 3);
    // the other child starts from nothing: their first run has nothing to differ from
    s.prof.active_ = 1;
    backwardFirst(s, false);
    CHECK(marks(s, MissionId::M1_1) == DONE && s.store.kids[102].memory[0] == Mission11ZoomZoom::BACKWARD + 1);
    // the bonus before the second star; and the guide's two runs for all three
    Sim t;
    t.intro(); t.hold(400, 150, 150); t.hold(2200, -150, 150, 180, true); t.hold(400, -150, -150); turnsAndStop(t);
    CHECK(marks(t, MissionId::M1_1) == (DONE | BONUS) && stars(t, MissionId::M1_1) == 2);
    backwardFirst(t, false);
    CHECK(marks(t, MissionId::M1_1) == OBJECTIVE_MASK && stars(t, MissionId::M1_1) == 3 && t.last.stars == 2);
    CHECK(t.log.back().kind == FeedbackKind::CELEBRATE && t.log.back().arg == 3); // the child's total is celebrated
}

// Rounds of 1.2 with a drive direction (and a behaviour) for each.
static uint8_t reverseRounds(std::vector<B> script, std::vector<bool> back)
{
    Sim s; introWithPrerequisites(s, MissionId::M1_2);
    Bot b; b.script = script;
    for (int t = 0; t < 400000 && s.run.phase() == Phase::RUNNING; t += 20)
    {
        int16_t o = b.out(s.now + 20);
        if (b.round && b.round <= back.size() && back[b.round - 1]) o = (int16_t)-o;
        s.tick(o, o);
        b.react(s);
    }
    CHECK(s.run.phase() == Phase::COMPLETED && stars(s, MissionId::M1_2) == objectiveStars(marks(s, MissionId::M1_2)));
    return marks(s, MissionId::M1_2);
}
static void go_backward()
{
    CHECK(reverseRounds({}, {false, true}) == OBJECTIVE_MASK);
    // only in a clean round: reversing and then missing STOP does not count
    CHECK(reverseRounds({B::PERFECT, B::PERFECT, B::NEVER_STOP, B::PERFECT, B::PERFECT, B::NO_GO, B::PERFECT}, {false, false, true}) == DONE);
    // the second star without the streak
    CHECK(reverseRounds({B::PERFECT, B::PERFECT, B::NO_GO, B::PERFECT, B::PERFECT, B::NO_GO, B::PERFECT}, {true}) == (DONE | OTHER));
}

static void creep(Sim &s, int pushes, int from = 24, int to = 10, int restMs = 200)
{   // pushes that together bring the wall from `from` to `to`
    for (int i = 0; i < pushes; i++)
    {
        park_in(s, 320, (int16_t)(from - (from - to) * i / pushes), (int16_t)(from - (from - to) * (i + 1) / pushes));
        s.dist = (int16_t)(from - (from - to) * (i + 1) / pushes);
        s.hold(restMs, 0, 0);
    }
}
static void creep_in()
{
    const int H = (int)cfg::PARK_HOLD_MS + 300;
    const int CLOSE = (int)cfg::PARK_LEAVE_WAIT_MS + 1000;
    auto parkOnce = [&](int pushes, int restMs) {
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 60, 40); s.hold(300, 0, 0);
        creep(s, pushes, 24, 10, restMs); park_stop(s, 10, H);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        s.hold(CLOSE, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED);
        return marks(s, MissionId::M1_3);
    };
    CHECK(parkOnce(3, 200) == (DONE | OTHER));
    CHECK(parkOnce(5, 200) == (DONE | OTHER));
    CHECK(parkOnce(2, 200) == DONE);
    CHECK(parkOnce(4, 60) == DONE);               // the stick was not released between them: one push
    {   // three short pushes are driving in, though none alone is long enough for a drive
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        s.dist = 40; s.hold(600, 0, 0);
        for (int16_t d : {24, 20, 15}) { park_in(s, 160, d, (int16_t)(d - 4)); s.dist = (int16_t)(d - 5); s.hold(200, 0, 0); }
        park_stop(s, 10, H); s.hold(CLOSE, 0, 0);
        CHECK(marks(s, MissionId::M1_3) == (DONE | OTHER));
    }
    {   // held forward all the way: one push; and pushes far from the wall do not count
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        for (int i = 0; i < 4; i++) { park_in(s, 200, 60, 50); s.hold(300, 0, 0); }
        park_in(s, 1500, 40, 10); park_stop(s, 10, H); s.hold(CLOSE, 0, 0);
        CHECK(marks(s, MissionId::M1_3) == DONE);
    }
    {   // pushes made inside the zone are not the approach
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 40, 10); s.hold(300, 0, 0);
        creep(s, 3, 10, 7); park_stop(s, 7, H); s.hold(CLOSE, 0, 0);
        CHECK(marks(s, MissionId::M1_3) == DONE);
    }
    {   // the guide: creep, hold, drive out, park again = three stars in one attempt
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 60, 40); s.hold(300, 0, 0); creep(s, 3); park_stop(s, 10, H);
        park_leave(s); park_in(s, 1500, 40, 9); park_stop(s, 9, H);
        CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_3) == OBJECTIVE_MASK && stars(s, MissionId::M1_3) == 3);
    }
    {   // creeping on the second park counts as well; pushes do not add up over two approaches
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        creep(s, 2); park_in(s, 400, 10, 10); park_stop(s, 10, H);
        park_leave(s); creep(s, 3); park_stop(s, 10, H);
        CHECK(marks(s, MissionId::M1_3) == OBJECTIVE_MASK);
        Sim t; introWithPrerequisites(t, MissionId::M1_3);
        park_in(t, 1000, 60, 40); t.hold(300, 0, 0); creep(t, 2); park_stop(t, 10, H);
        park_leave(t); creep(t, 2); park_in(t, 400, 10, 10); park_stop(t, 10, H);
        CHECK(t.run.phase() == Phase::COMPLETED && marks(t, MissionId::M1_3) == (DONE | BONUS));
    }
    {   // a bump spoils the approach and its pushes
        Sim s; introWithPrerequisites(s, MissionId::M1_3);
        park_in(s, 1000, 60, 40); s.hold(300, 0, 0); creep(s, 3, 24, 12);
        s.dist = 8; s.hold(400, 120, 120); s.bump = true; s.tick(120, 120); s.bump = false;
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 1);
        park_leave(s, 8, 40); park_in(s, 1500, 40, 10); park_stop(s, 10, H); s.hold(CLOSE, 0, 0);
        CHECK(marks(s, MissionId::M1_3) == DONE);
    }
}

static void happy_lights()
{
    auto toCue = [](Sim &s) {   // drive until the lights play
        for (int t = 0; t < 5000 && !s.count(FeedbackKind::DELIVERY_CUE); t += 20) s.tick(150, 150);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE) == 1);
    };
    {   // the guide: stop for the lights, carry on, ease into the end = three stars in one run
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s);
        d_roll(s, 500); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE_STOP) == 1 && s.count(FeedbackKind::DELIVERY_SHORT) == 0);
        d_rest(s, 10000);                                       // however long the child waits
        CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        d_roll(s, 100); d_rest(s);                              // a tap does not end the delivery
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 0);
        d_roll(s, 1400); d_ease(s, 150, 600); d_rest(s);        // about 29 + 27 cm: only together a delivery
        CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_4) == OBJECTIVE_MASK);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE) == 1 && stars(s, MissionId::M1_4) == 3);
    }
    {   // a gentle cue stop is not a gentle end: hard stop, even right after setting off again
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s); d_roll(s, 300); d_ease(s, 150, 600); d_rest(s, 320);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE_STOP) == 1);
        d_roll(s, 800); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_4) == (DONE | OTHER));
    }
    {   // ignored or answered too late: no second star
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s); d_roll(s, (int)cfg::DELIVERY_CUE_RESPONSE_MS + 100); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE_STOP) == 0);
        CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_4) == DONE);
    }
    {   // a pause too short to be a full stop is not a cue stop
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s); d_roll(s, 300); d_rest(s, 200); d_roll(s, 2200); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE_STOP) == 0 && marks(s, MissionId::M1_4) == DONE);
    }
    {   // stopping for the lights already at the destination and staying: delivered, without the second star
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s); d_roll(s, 1400); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE_STOP) == 1 && s.run.phase() == Phase::RUNNING);
        d_rest(s, (int)cfg::DELIVERY_CUE_RESUME_MS);
        CHECK(s.run.phase() == Phase::COMPLETED && marks(s, MissionId::M1_4) == DONE);
    }
    {   // an unfinished delivery earns nothing from its cue; the next one starts from zero with its own cue
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        toCue(s); d_rest(s); d_roll(s, 700); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.store.commits == 0);
        d_roll(s, 3400); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_CUE) == 2 && marks(s, MissionId::M1_4) == DONE);
    }
    {   // bonus first, the second star on a later attempt
        Sim s; introWithPrerequisites(s, MissionId::M1_4);
        d_roll(s, 3000); d_ease(s, 150, 600); d_rest(s);
        CHECK(marks(s, MissionId::M1_4) == (DONE | BONUS));
        s.log.clear(); s.intro(MissionId::M1_4);
        toCue(s); d_rest(s); d_roll(s, 2200); d_rest(s);
        CHECK(s.last.stars == 2 && marks(s, MissionId::M1_4) == OBJECTIVE_MASK && stars(s, MissionId::M1_4) == 3);
    }
}

void run_adventure1_tests()
{
    happy_path();
    actions_must_be_real();
    missing_action_hints();
    spin_bonus();
    go_and_stop();
    parking();
    delivery();
    zoom_opening();
    go_backward();
    creep_in();
    happy_lights();
}
