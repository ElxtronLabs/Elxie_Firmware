// Mission engine: lifecycle, attribution, commit handling, two children, begin rules, unlocks and the
// development store. Mission 1.1 is the vehicle for the engine checks; each adventure's own rules are
// tested in test_adventure<N>.cpp.
#include "test_common.h"

static void cancel_leaves_no_trace()
{
    Sim s; s.intro();
    s.hold(400, 150, 150); s.hold(400, -150, -150); s.hold(400, -150, 150); s.hold(400, 150, -150); // not stopped yet
    CHECK(s.run.phase() == Phase::RUNNING);
    StepResult r = s.run.cancel(s.now);
    CHECK(r.phase == Phase::CANCELLED && r.stopMotion && !r.manualDriveAllowed);
    s.hold(1000, 0, 0);
    CHECK(s.run.phase() == Phase::CANCELLED && s.store.commits == 0);
    CHECK(s.store.awards(101, MissionId::M1_1) == 0);
    // a new attempt gets a new identity
    const uint32_t first = s.run.key().attemptId;
    CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
    CHECK(s.run.key().attemptId != first);
}

static void switching_child()
{
    {   // during play: the attempt is cancelled; nobody gets anything
        Sim s; s.intro();
        s.hold(400, 150, 150);
        s.prof.active_ = 1;
        s.tick(150, 150);
        CHECK(s.run.phase() == Phase::CANCELLED && s.last.stopMotion);
        s.hold(400, 0, 0);
        CHECK(s.store.commits == 0);
        // B starts fresh and gets only B's result
        CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
        CHECK(s.run.key().profileId == 102);
        s.hold(1200, 0, 0); s.fiveActions(); s.hold(200, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED);
        CHECK(s.store.awards(102, MissionId::M1_1) == 1 && s.store.awards(101, MissionId::M1_1) == 0);
        CHECK(s.store.kids[101].best[0] == 0);
    }
    {   // while A's result is being saved: it still lands on A only, B hears nothing, B waits
        Sim s; s.store.pendingCalls = 40; s.intro(); s.fiveActions();
        CHECK(s.run.phase() == Phase::EVALUATING);
        s.prof.active_ = 1;
        s.tick(0, 0);
        CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::BUSY);
        s.hold(1200, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED);
        CHECK(s.store.awards(101, MissionId::M1_1) == 1 && s.store.kids[102].applied.empty());
        CHECK(s.count(FeedbackKind::CELEBRATE) == 0); // not announced to the other child
        CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
        CHECK(s.run.key().profileId == 102);
    }
    {   // the generation changing (reset, transfer) invalidates the attempt too
        Sim s; s.intro(); s.hold(400, 150, 150);
        s.prof.generation = 2;
        s.tick(150, 150);
        CHECK(s.run.phase() == Phase::CANCELLED);
    }
    {   // the child is removed
        Sim s; s.intro(); s.prof.active_ = -1; s.tick(0, 0);
        CHECK(s.run.phase() == Phase::CANCELLED);
        CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::NO_PROFILE);
    }
}

static void commit_trouble()
{
    {   // the write succeeded but the reply was lost: the same key is reconciled, one award
        Sim s; s.store.lostReply = true; s.intro(); s.fiveActions(); s.hold(1000, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.store.awards(101, MissionId::M1_1) == 1);
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
    }
    {   // a long wait for the store: the child is told about the save problem once, no success meanwhile
        Sim s; s.store.pendingCalls = 100000; s.intro(); s.fiveActions(); s.hold(8000, 0, 0);
        CHECK(s.run.phase() == Phase::EVALUATING && s.count(FeedbackKind::SAVE_PROBLEM) == 1 && s.count(FeedbackKind::CELEBRATE) == 0);
        CHECK(s.last.stopMotion);
    }
    {   // a failed save: no stars, a retry is a new attempt and can succeed
        Sim s; s.store.failNext = 1; s.intro(); s.fiveActions(); s.hold(200, 0, 0);
        CHECK(s.run.phase() == Phase::FAILED && s.count(FeedbackKind::SAVE_PROBLEM) == 1);
        CHECK(s.store.awards(101, MissionId::M1_1) == 0 && s.store.kids[101].best[0] == 0);
        const uint32_t first = s.run.key().attemptId;
        s.intro(); s.fiveActions(); s.hold(200, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.run.key().attemptId != first);
        CHECK(s.store.awards(101, MissionId::M1_1) == 1);
    }
    {   // the child changed elsewhere meanwhile: re-read the revision and submit again
        Sim s; s.store.bumpRevision = true; s.intro(); s.fiveActions(); s.hold(300, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.store.awards(101, MissionId::M1_1) == 1);
    }
    {   // progress that cannot be read: the attempt does not start / fails safely
        Sim s; s.store.readFails = true;
        CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::STORE_ERROR);
        Sim t; t.prof.failAlloc = true;
        CHECK(t.run.startAttempt(MissionId::M1_1, t.now) == MissionRunner::BeginResult::STORE_ERROR);
    }
}

static void begin_rules()
{
    Sim s;
    CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
    CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::BUSY);
    CHECK(s.run.startAttempt(MissionId::NONE, s.now) == MissionRunner::BeginResult::BUSY);
    Sim t;
    CHECK(t.run.startAttempt(MissionId::NONE, t.now) == MissionRunner::BeginResult::UNKNOWN_MISSION);
    CHECK(t.run.startAttempt(MissionId::M2_1, t.now) == MissionRunner::BeginResult::LOCKED);    // adventure 2 is closed
    t.store.kids[101].best[3] = 1;                                                              // old out-of-order checkride
    CHECK(t.run.startAttempt(MissionId::M2_1, t.now) == MissionRunner::BeginResult::LOCKED);
    for (uint8_t i = 0; i < 3; ++i) t.store.kids[101].best[i] = 1;
    CHECK(t.run.startAttempt(MissionId::M2_1, t.now) == MissionRunner::BeginResult::OK);        // Adventure 1 done: 2.1 opens
    CHECK(t.run.startAttempt(MissionId::M3_1, t.now) == MissionRunner::BeginResult::BUSY);
    Sim t2;
    for (uint8_t i = 0; i < 10; ++i) t2.store.kids[101].best[i] = 1;
    CHECK(t2.run.startAttempt(MissionId::M3_1, t2.now) == MissionRunner::BeginResult::OK);     // Adventure 2 done: 3.1 opens
    Sim t4; // Adventure 4 is written: open once 1.1-3.5 each have a star, locked before
    for (uint8_t i = 0; i < 14; ++i) t4.store.kids[101].best[i] = 1;
    CHECK(t4.run.startAttempt(MissionId::M4_1, t4.now) == MissionRunner::BeginResult::LOCKED);
    t4.store.kids[101].best[14] = 1;
    CHECK(t4.run.startAttempt(MissionId::M4_1, t4.now) == MissionRunner::BeginResult::OK);
    // the other child's progress does not unlock anything for this one
    Sim u;
    for (uint8_t i = 0; i < 4; ++i) u.store.kids[102].best[i] = 3;
    CHECK(u.run.startAttempt(MissionId::M2_1, u.now) == MissionRunner::BeginResult::LOCKED);
    // while nothing is running the runner asks for nothing
    Sim v; StepResult r = v.run.step(v.now, Observation());
    CHECK(r.phase == Phase::IDLE && !r.manualDriveAllowed && r.feedbackCount == 0);
    // replay never lowers the best result
    Sim w; w.store.kids[101].best[0] = 3; w.intro(); w.fiveActions(); w.hold(200, 0, 0);
    CHECK(w.run.phase() == Phase::COMPLETED && w.store.kids[101].best[0] == 3);
}

static void progression_rules()
{
    uint8_t best[MISSION_COUNT] = {};
    using namespace progression;
    CHECK(!unlocked(MissionId::NONE, best) && !unlocked(static_cast<MissionId>(MISSION_COUNT + 1), best));
    best[3] = 2;  // A saved checkride star cannot skip missing prerequisites.
    CHECK(!unlocked(MissionId::M2_1, best));
    best[3] = 0;
    for (uint8_t i = 0; i < MISSION_COUNT; ++i)
    {
        CHECK(unlocked(static_cast<MissionId>(i + 1), best));
        if (i + 1 < MISSION_COUNT) CHECK(!unlocked(static_cast<MissionId>(i + 2), best));
        best[i] = 1;
    }
    CHECK(isCheckride(MissionId::M1_4) && isCheckride(MissionId::M2_6) && !isCheckride(MissionId::M2_5));
    uint8_t full[MISSION_COUNT];
    for (auto &b : full) b = 3;
    CHECK(totalStars(full) == 66 && totalStars(full, 10) == 30);
    full[0] = 9;                                       // never above three per mission
    CHECK(totalStars(full) == 66);
    CHECK(adventureOf(MissionId::M2_6) == 2 && adventureOf(MissionId::M4_7) == 4 && adventureOf(MissionId::NONE) == 0);
}

static void drive_gating()
{
    Sim s;
    CHECK(s.run.startAttempt(MissionId::M1_1, s.now) == MissionRunner::BeginResult::OK);
    s.hold(500, 150, 150);                                 // introduction: no driving yet, nothing counted
    CHECK(!s.last.manualDriveAllowed && s.count(FeedbackKind::ACTION_SEEN) == 0);
    s.hold(1000, 0, 0);
    CHECK(s.last.manualDriveAllowed);
}

static void sim_profiles_behave()
{
    // the development store used on the robot behaves like the real one must
    SimProfiles sim;
    MissionRunner run;
    run.begin(&sim, &sim);
    Ms now = 1000;
    auto tick = [&](int16_t l, int16_t r) { Observation o; o.leftOut = l; o.rightOut = r; now += 20; return run.step(now, o); };
    CHECK(run.startAttempt(MissionId::M1_1, now) == MissionRunner::BeginResult::OK);
    for (int t = 0; t < 1200; t += 20) tick(0, 0);
    for (int t = 0; t < 400; t += 20) tick(150, 150);
    for (int t = 0; t < 400; t += 20) tick(-150, -150);
    for (int t = 0; t < 400; t += 20) tick(-150, 150);
    for (int t = 0; t < 400; t += 20) tick(150, -150);
    StepResult r;
    for (int t = 0; t < 400; t += 20) r = tick(0, 0);
    CHECK(run.phase() == Phase::COMPLETED && r.stars == 1);
    ProgressView v;
    CHECK(sim.read(1, 1, v) && v.bestStars[0] == 1 && v.revision == 1);
    const AttemptKey done = run.key();
    Candidate c; c.key = done; c.stars = c.evidence = 1; c.expectedRevision = 1;
    CHECK(sim.commit(c).status == CommitStatus::ALREADY_APPLIED);          // same key again: no second award
    CHECK(sim.read(1, 1, v) && v.revision == 1);
    c.key.attemptId = 99; c.stars = 2; c.evidence = 5; c.expectedRevision = 0;
    CHECK(sim.commit(c).status == CommitStatus::CONFLICT);                 // stale revision
    c.expectedRevision = 1;
    CHECK(sim.commit(c).status == CommitStatus::COMMITTED && sim.read(1, 1, v) && v.bestStars[0] == 2);
    c.key.attemptId = 100; c.evidence = 3; c.expectedRevision = 2;
    CHECK(sim.commit(c).status == CommitStatus::COMMITTED && sim.read(1, 1, v) && v.bestStars[0] == 3); // merged
    c.key.attemptId = 101; c.stars = 3; c.expectedRevision = 3;
    CHECK(sim.commit(c).status == CommitStatus::FAILED);                   // stars that the objectives do not add up to
    CHECK(sim.allocateAttemptId() != sim.allocateAttemptId());
}


static void one_runner_many_missions()
{
    // the mission object is rebuilt in the runner's single storage block for each attempt:
    // different missions in turn behave as themselves, with nothing left over from the last one
    Sim s;
    for (uint8_t i = 0; i < 3; ++i) s.store.kids[101].best[i] = 1;
    const MissionId order[] = {MissionId::M1_3, MissionId::M1_4, MissionId::M1_1, MissionId::M1_3, MissionId::M1_2, MissionId::M1_4};
    for (MissionId m : order)
    {
        s.log.clear();
        s.intro(m);
        CHECK(s.run.phase() == Phase::RUNNING && s.run.key().missionId == m);
        // only the parking mission asks for a closer collision stop
        CHECK((s.last.obstacleStopCm != 0) == (m == MissionId::M1_3));
        s.hold(400, 150, 150);
        s.run.cancel(s.now);
        CHECK(s.run.phase() == Phase::CANCELLED);
    }
    CHECK(s.store.commits == 0);
}

int main()
{
    cancel_leaves_no_trace();
    switching_child();
    commit_trouble();
    begin_rules();
    progression_rules();
    drive_gating();
    sim_profiles_behave();
    one_runner_many_missions();
    run_adventure1_tests();
    run_adventure2_tests();
    run_adventure3_tests();
    run_adventure4_tests();
    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("mission engine tests passed\n");
    return 0;
}
