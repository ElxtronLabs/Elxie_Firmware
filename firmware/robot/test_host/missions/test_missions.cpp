// Mission engine and Mission 1.1: lifecycle, scoring, attribution, commit handling, two children.
#include <cstdio>
#include <map>
#include <vector>
#include "MissionRunner.h"
#include "Progression.h"
#include "SimProfiles.h"

using namespace mission;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

// ---- two in-memory children (the real ones come from the profile service)
struct FakeProfiles : ProfilePort
{
    int active_ = -1;
    uint32_t ids[2] = {101, 102};
    uint32_t generation = 1, next = 1;
    bool failAlloc = false;
    ProfileInfo active() override
    {
        ProfileInfo p;
        if (active_ >= 0) { p.valid = true; p.robotId = 7; p.generation = generation; p.profileId = ids[active_]; }
        return p;
    }
    uint32_t allocateAttemptId() override { return failAlloc ? 0 : next++; }
};

// ---- an in-memory progress store with injectable trouble
struct FakeStore : ProgressPort
{
    struct Child { uint32_t revision = 0; uint8_t best[MISSION_COUNT] = {}; uint8_t evidence[MISSION_COUNT] = {}; std::vector<AttemptKey> applied; };
    std::map<uint32_t, Child> kids;
    int pendingCalls = 0;       // a new key answers PENDING this many times before it is applied
    bool lostReply = false;     // applied at once, but the reply is lost: PENDING, then ALREADY_APPLIED
    int lostCalls = 0;
    int failNext = 0;           // answer FAILED (nothing applied)
    bool bumpRevision = false;  // someone else changed the child: the first commit conflicts
    bool readFails = false;
    int commits = 0;

    bool read(uint32_t pid, uint32_t, ProgressView &out) override
    {
        if (readFails) return false;
        Child &c = kids[pid];
        out.revision = c.revision;
        for (uint8_t i = 0; i < MISSION_COUNT; i++) out.bestStars[i] = c.best[i];
        return true;
    }
    static bool has(const Child &c, const AttemptKey &k) { for (auto &a : c.applied) if (a == k) return true; return false; }
    CommitReply commit(const Candidate &cand) override
    {
        commits++;
        Child &c = kids[cand.key.profileId];
        CommitReply r;
        if (has(c, cand.key))
        {
            if (lostReply && lostCalls > 0) { lostCalls--; r.status = CommitStatus::PENDING; return r; }
            r.status = CommitStatus::ALREADY_APPLIED; r.revision = c.revision; r.bestStars = c.best[(uint8_t)cand.key.missionId - 1];
            return r;
        }
        if (failNext > 0) { failNext--; r.status = CommitStatus::FAILED; return r; }
        if (bumpRevision) { bumpRevision = false; c.revision++; }
        if (cand.expectedRevision != c.revision) { r.status = CommitStatus::CONFLICT; r.revision = c.revision; return r; }
        if (pendingCalls > 0) { pendingCalls--; r.status = CommitStatus::PENDING; return r; }
        const uint8_t i = (uint8_t)cand.key.missionId - 1;
        if (cand.stars > c.best[i]) c.best[i] = cand.stars;
        c.evidence[i] |= cand.evidence;
        c.revision++;
        c.applied.push_back(cand.key);
        if (lostReply) { lostCalls = 2; r.status = CommitStatus::PENDING; return r; }
        r.status = CommitStatus::COMMITTED; r.revision = c.revision; r.bestStars = c.best[i];
        return r;
    }
    int awards(uint32_t pid, MissionId m) { int n = 0; for (auto &a : kids[pid].applied) if (a.missionId == m) n++; return n; }
};

struct Sim
{
    FakeProfiles prof;
    FakeStore store;
    MissionRunner run;
    Ms now = 1000;
    StepResult last;
    std::vector<Feedback> log;
    std::vector<Ms> logT;
    bool stopSeen = false;
    Sim(int child = 0) { prof.active_ = child; run.begin(&prof, &store); }
    int16_t dist = -1; bool bump = false;   // the front sensor and the IMU, for Mission 1.3
    void tick(int16_t l, int16_t r, int16_t yaw = 0, bool yawOk = false)
    {
        Observation o; o.leftOut = l; o.rightOut = r; o.yawValid = yawOk; o.yawRateDps = yaw;
        o.distanceCm = dist; o.bump = bump;
        now += 20;
        last = run.step(now, o);
        for (uint8_t i = 0; i < last.feedbackCount; i++) { log.push_back(last.feedback[i]); logT.push_back(now); }
        if (last.stopMotion) stopSeen = true;
    }
    void hold(int ms, int16_t l, int16_t r, int16_t yaw = 0, bool yawOk = false) { for (int t = 0; t < ms; t += 20) tick(l, r, yaw, yawOk); }
    int count(FeedbackKind k) { int n = 0; for (auto &f : log) if (f.kind == k) n++; return n; }
    void intro(MissionId m = MissionId::M1_1) { CHECK(run.startAttempt(m, now) == MissionRunner::BeginResult::OK); hold(1200, 0, 0); }
    void fiveActions()
    {
        hold(400, 150, 150);   // forward
        hold(400, -150, -150); // backward
        hold(400, -150, 150);  // turn left on the spot
        hold(400, 150, -150);  // turn right on the spot
        hold(400, 0, 0);       // let go
    }
};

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
    {   // a full spin on the spot (180 deg/s for 2.2 s = 396 deg) before the five actions: three stars
        Sim s; s.intro();
        s.hold(2200, -150, 150, 180, true);
        s.hold(400, 150, 150); s.hold(400, -150, -150); s.hold(400, 150, -150); s.hold(400, 0, 0);
        s.hold(400, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3 && s.store.kids[101].best[0] == 3);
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
        CHECK(t.last.stars == 3);
    }
}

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
    t.store.kids[101].best[3] = 1;                                                              // 1.4 checkride passed
    CHECK(t.run.startAttempt(MissionId::M2_1, t.now) == MissionRunner::BeginResult::UNKNOWN_MISSION);
    // the other child's progress does not unlock anything for this one
    Sim u; u.store.kids[102].best[3] = 3;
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
    CHECK(unlocked(MissionId::M1_3, best) && !unlocked(MissionId::M2_1, best) && !unlocked(MissionId::M4_1, best));
    best[3] = 1;                                      // 1.4 with one star opens adventure 2 only
    CHECK(unlocked(MissionId::M2_6, best) && !unlocked(MissionId::M3_1, best));
    best[9] = 1; best[14] = 1; best[21] = 3;
    CHECK(unlocked(MissionId::M3_5, best) && unlocked(MissionId::M4_7, best));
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
    Sim s; s.intro(MissionId::M1_2);
    Bot b; b.script = {behaviour};
    play12(s, b, 40000, true);
    for (auto &f : s.log) if (isResult(f.kind)) return f.kind;
    return FeedbackKind::INVITE;
}

static void go_and_stop()
{
    {   // a perfect child: five clean rounds, the streak bonus, and only then the stars
        Sim s; s.store.pendingCalls = 30; s.intro(MissionId::M1_2);
        Bot b;
        play12(s, b, 200000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
        CHECK(s.count(FeedbackKind::SIGNAL_GO) == 5 && s.count(FeedbackKind::SIGNAL_STOP) == 5 && s.count(FeedbackKind::ROUND_CLEAN) == 5);
        CHECK(s.store.kids[101].best[1] == 3 && s.store.awards(101, MissionId::M1_2) == 1);
        CHECK(s.store.kids[101].evidence[1] == (Mission12GoStop::EVIDENCE_BASE | Mission12GoStop::EVIDENCE_STREAK));
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
        // the five clean rounds were counted 1..5
        int expect = 1;
        for (auto &f : s.log) if (f.kind == FeedbackKind::ROUND_CLEAN) CHECK(f.arg == expect++);
    }
    {   // misses never end the game: a missed round is played again; no streak of three = one star
        Sim s; s.intro(MissionId::M1_2);
        Bot b; b.script = {B::PERFECT, B::NO_GO, B::PERFECT, B::PERFECT, B::NEVER_STOP, B::PERFECT, B::PERFECT};
        play12(s, b, 400000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
        CHECK(s.count(FeedbackKind::ROUND_CLEAN) == 5 && s.count(FeedbackKind::ROUND_MISS_GO) == 1 && s.count(FeedbackKind::ROUND_MISS_STOP) == 1);
        CHECK(s.store.kids[101].evidence[1] == Mission12GoStop::EVIDENCE_BASE);
    }
    {   // a streak of three anywhere earns the bonus, even after an early miss
        Sim s; s.intro(MissionId::M1_2);
        Bot b; b.script = {B::NO_GO, B::PERFECT, B::PERFECT, B::PERFECT, B::PERFECT, B::PERFECT};
        play12(s, b, 400000);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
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
        Sim s; s.intro(MissionId::M1_2);
        Bot b; b.script = {B::NO_GO, B::NO_GO, B::NO_GO, B::NO_GO, B::PERFECT};
        for (int t = 0; t < 300000 && s.count(FeedbackKind::ROUND_CLEAN) < 1; t += 20) { const int16_t o = b.out(s.now + 20); s.tick(o, o); b.react(s); }
        CHECK(s.count(FeedbackKind::ROUND_MISS_GO) == 4 && s.count(FeedbackKind::HINT_NUDGE) == 2);
        for (auto &f : s.log) if (f.kind == FeedbackKind::HINT_NUDGE) CHECK(f.arg == Mission12GoStop::HINT_GO);
    }
    {   // signal lengths stay inside their limits; the same attempt repeats exactly
        Sim s; s.intro(MissionId::M1_2);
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
        Sim t; t.intro(MissionId::M1_2);
        Bot c;
        play12(t, c, 200000);
        CHECK(t.log.size() == s.log.size() && t.logT == s.logT);   // same attempt id, same schedule
    }
    {   // the remote may drive through every part of a round; cancelling leaves nothing behind
        Sim s; s.intro(MissionId::M1_2);
        CHECK(s.last.manualDriveAllowed);
        Bot b;
        for (int t = 0; t < 6000; t += 20) { const int16_t o = b.out(s.now + 20); s.tick(o, o); b.react(s); CHECK(s.last.manualDriveAllowed); }
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion);
        s.hold(2000, 0, 0);
        CHECK(s.store.commits == 0);
    }
    {   // the other child switching in mid-round cancels it as in 1.1
        Sim s; s.intro(MissionId::M1_2);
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
    {   // a gentle park: one star, only after the bonus window closes; nothing before the commit
        Sim s; s.intro(MissionId::M1_3);
        CHECK(s.last.obstacleStopCm == Mission13Park().obstacleStopCm() && s.last.obstacleStopCm == cfg::PARK_STOP_CM);
        park_in(s, 1500, 40, 10);
        park_stop(s, 10, 500);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);          // not held long enough yet
        park_stop(s, 10, 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        for (auto &f : s.log) if (f.kind == FeedbackKind::PARK_OK) CHECK(f.arg == 1);
        s.hold(14000, 0, 0);                                  // waiting to see whether the child goes again
        CHECK(s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        s.hold(1500, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1 && s.store.kids[101].best[2] == 1);
        CHECK(s.store.kids[101].evidence[2] == Mission13Park::EVIDENCE_BASE && s.store.awards(101, MissionId::M1_3) == 1);
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
    }
    {   // park twice: three stars, and the second park needs a real drive out and back in
        Sim s; s.store.pendingCalls = 10; s.intro(MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, 900);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        park_stop(s, 10, 3000);                               // staying put is not a second park
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        s.dist = 10; s.bump = true; s.hold(1000, 120, 120);   // pushing on after parking: the park stands, no scolding
        s.bump = false; s.hold(500, 0, 0);
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 0);
        park_leave(s);
        CHECK(s.run.phase() == Phase::RUNNING);
        park_in(s, 1500, 40, 9); park_stop(s, 9, 900);
        CHECK(s.count(FeedbackKind::PARK_OK) == 2);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
        CHECK(s.store.kids[101].evidence[2] == (Mission13Park::EVIDENCE_BASE | Mission13Park::EVIDENCE_TWICE));
        CHECK(s.store.awards(101, MissionId::M1_3) == 1);
    }
    {   // leaving but never parking again: one star when the second window closes
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, 900);
        park_leave(s);
        s.dist = 40; s.hold(44000, 0, 0);
        CHECK(s.run.phase() == Phase::RUNNING);
        s.hold(1500, 0, 0);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
    }
    {   // a bump spoils the park; backing out and parking gently is fine; no game over
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1000, 40, 12);
        s.dist = 8; s.bump = true; s.tick(120, 120); s.bump = false;
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 1);
        park_stop(s, 8, 3000);                                // stopped in the zone, but it bumped
        CHECK(s.count(FeedbackKind::PARK_OK) == 0 && s.run.phase() == Phase::RUNNING);
        park_leave(s, 8, 40);
        park_in(s, 1500, 40, 10); park_stop(s, 10, 900);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1 && s.count(FeedbackKind::PARK_BUMP) == 1);
    }
    {   // the start-up jolt, a stop jolt and a bump with no wall near are not bumps
        Sim s; s.intro(MissionId::M1_3);
        s.dist = 15; s.bump = true; s.tick(120, 120); s.tick(120, 120);   // just started driving, wall near
        s.bump = false; s.hold(1000, 120, 120);
        s.bump = true; s.dist = 60; s.tick(120, 120); s.bump = false;      // far from any wall
        s.dist = 10; s.bump = true; s.tick(0, 0); s.bump = false;          // the jolt of stopping
        CHECK(s.count(FeedbackKind::PARK_BUMP) == 0);
    }
    {   // being stopped near a wall without having driven in is not a park
        Sim s; s.intro(MissionId::M1_3);
        park_stop(s, 10, 5000);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_in(s, 200, 10, 10);                               // a tap forward, not a drive
        park_stop(s, 10, 2000);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
    }
    {   // zone edges: too far and too close are not parked
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1000, 40, 20); park_stop(s, 20, 3000);      // too far
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_in(s, 600, 20, 14); park_stop(s, 14, 900);        // far edge: in
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        Sim t; t.intro(MissionId::M1_3);
        park_in(t, 1000, 40, 5); park_stop(t, 6, 1000);        // too close
        CHECK(t.count(FeedbackKind::PARK_OK) == 0);
        park_stop(t, 6, 1000);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);         // kindly: back up a little
        for (auto &f : t.log) if (f.kind == FeedbackKind::HINT_NUDGE) CHECK(f.arg == Mission13Park::HINT_BACK_UP);
        park_stop(t, 6, 3000);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);         // only once
        park_leave(t, 6, 10);                                  // backs up a little: now in the zone
        park_stop(t, 10, 900);
        CHECK(t.count(FeedbackKind::PARK_OK) == 1);
    }
    {   // sensor trouble: short dropouts are tolerated, a long one restarts the hold, stale readings never park
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1500, 40, 10);
        s.dist = 10; s.hold(300, 0, 0);
        s.dist = -1; s.hold(200, 0, 0);
        s.dist = 10; s.hold(300, 0, 0);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        Sim t; t.intro(MissionId::M1_3);
        park_in(t, 1500, 40, 10);
        t.dist = 10; t.hold(300, 0, 0);
        t.dist = -1; t.hold(600, 0, 0);
        CHECK(t.count(FeedbackKind::PARK_OK) == 0);
        Sim w; w.intro(MissionId::M1_3);                       // after a long dropout the hold starts again
        park_in(w, 1500, 40, 10);
        w.dist = 10; w.hold(300, 0, 0);
        w.dist = -1; w.hold(600, 0, 0);
        w.dist = 10; w.hold(200, 0, 0);
        CHECK(w.count(FeedbackKind::PARK_OK) == 0);
        w.hold(500, 0, 0);
        CHECK(w.count(FeedbackKind::PARK_OK) == 1);
        Sim u; u.intro(MissionId::M1_3);
        park_in(u, 1500, 40, 10);
        u.dist = -1; u.hold(5000, 0, 0);                       // no echo at all: never a park
        CHECK(u.count(FeedbackKind::PARK_OK) == 0);
    }
    {   // moving again during the hold restarts it
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1500, 40, 10);
        park_stop(s, 10, 400);
        park_in(s, 100, 10, 9);
        park_stop(s, 9, 400);
        CHECK(s.count(FeedbackKind::PARK_OK) == 0);
        park_stop(s, 9, 300);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
    }
    {   // help: nudge at 20 s, example at 40 s, never the answer; progress restarts the ladder
        Sim s; s.intro(MissionId::M1_3);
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
        Sim s; s.intro(MissionId::M1_3);
        park_in(s, 1500, 40, 10); park_stop(s, 10, 900);
        CHECK(s.count(FeedbackKind::PARK_OK) == 1);
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion && r.obstacleStopCm == 0);
        s.hold(20000, 0, 0);
        CHECK(s.store.commits == 0);
        Sim t; t.intro(MissionId::M1_3);
        park_in(t, 1500, 40, 10); park_stop(t, 10, 900);
        t.prof.active_ = 1; t.tick(0, 0);
        CHECK(t.run.phase() == Phase::CANCELLED && t.store.commits == 0);
    }
    {   // unlocked as part of Adventure 1; the closer collision stop is only asked for while running
        Sim s;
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
    {   // a gentle stop in the window: three stars, only after the commit
        Sim s; s.store.pendingCalls = 10; s.intro(MissionId::M1_4);
        d_roll(s, 3000); d_ease(s, 150, 600); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_OK) == 1 && count14(s, FeedbackKind::DELIVERY_OK, 1) == 1);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
        CHECK(s.store.kids[101].best[3] == 3 && s.store.awards(101, MissionId::M1_4) == 1);
        CHECK(s.store.kids[101].evidence[3] == (Mission14Delivery::EVIDENCE_BASE | Mission14Delivery::EVIDENCE_GENTLE));
        CHECK(s.count(FeedbackKind::CELEBRATE) == 1);
        CHECK(s.last.obstacleStopCm == 0);                      // normal Free Ride collision stop
    }
    {   // a hard stop in the window still delivers, one star, and says how to do better
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 3400); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
        CHECK(count14(s, FeedbackKind::DELIVERY_OK, 0) == 1);
        CHECK(s.store.kids[101].evidence[3] == Mission14Delivery::EVIDENCE_BASE);
    }
    {   // the gentleness boundary: about 300 ms of easing from 150 is the limit
        Sim a; a.intro(MissionId::M1_4); d_roll(a, 3000); d_ease(a, 150, 100); d_rest(a);
        CHECK(a.last.stars == 1);
        Sim b; b.intro(MissionId::M1_4); d_roll(b, 3000); d_ease(b, 150, 200); d_rest(b);
        CHECK(b.last.stars == 1);
        Sim c; c.intro(MissionId::M1_4); d_roll(c, 3000); d_ease(c, 150, 500); d_rest(c);
        CHECK(c.last.stars == 3);
    }
    {   // the ramp is timed from 80 % of the cruise level: 360 ms of easing from 150 is exactly the limit
        Sim s; s.intro(MissionId::M1_4); d_roll(s, 3000); d_ease(s, 150, 360); d_rest(s);
        CHECK(s.last.stars == 3);
        // a two-step stop (hard drop to a creep, then off) is judged on the whole slowing from 80 %
        Sim t; t.intro(MissionId::M1_4); d_roll(t, 3000); d_roll(t, 400, 40); d_rest(t);
        CHECK(t.last.stars == 3);
        // a hard stop to rest from a creep after reversing is not gentle: forward 90 cm, back 25 cm, then off
        Sim u; u.intro(MissionId::M1_4); d_roll(u, 5100); d_roll(u, 1400, -150); d_rest(u);
        CHECK(u.run.phase() == Phase::COMPLETED && u.last.stars == 1);
    }
    {   // a slow cruise and a short stop is gentle: the limit is a rate, not a time
        Sim s; s.intro(MissionId::M1_4); d_roll(s, 5200, 100); d_ease(s, 100, 300); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
        Sim t; t.intro(MissionId::M1_4); d_roll(t, 5200, 100); d_ease(t, 100, 100); d_rest(t);
        CHECK(t.run.phase() == Phase::COMPLETED && t.last.stars == 1);
    }
    {   // easing off early, then a hard stop from a creep, is judged on the last second
        Sim s; s.intro(MissionId::M1_4); d_roll(s, 1500, 200); d_ease(s, 200, 1000); d_roll(s, 1000, 150); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 1);
    }
    {   // too short, too long: told apart, nothing awarded, played again; then a good one counts
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 1500); d_rest(s);                             // about 26 cm
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        d_roll(s, 5500); d_rest(s);                             // about 97 cm
        CHECK(s.count(FeedbackKind::DELIVERY_LONG) == 1 && s.run.phase() == Phase::RUNNING && s.store.commits == 0);
        d_roll(s, 3400); d_ease(s, 150, 600); d_rest(s);
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3 && s.count(FeedbackKind::DELIVERY_OK) == 1);
    }
    {   // window edges (40 and 80 cm at output 150: 2.27 s and 4.55 s)
        Sim a; a.intro(MissionId::M1_4); d_roll(a, 2200); d_rest(a);
        CHECK(a.count(FeedbackKind::DELIVERY_SHORT) == 1);
        Sim b; b.intro(MissionId::M1_4); d_roll(b, 2400); d_rest(b);
        CHECK(b.count(FeedbackKind::DELIVERY_OK) == 1);
        Sim c; c.intro(MissionId::M1_4); d_roll(c, 4400); d_rest(c);
        CHECK(c.count(FeedbackKind::DELIVERY_OK) == 1);
        Sim d; d.intro(MissionId::M1_4); d_roll(d, 4700); d_rest(d);
        CHECK(d.count(FeedbackKind::DELIVERY_LONG) == 1);
    }
    {   // taps are ignored, turning on the spot and backing up are not distance
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 300); d_rest(s);
        s.hold(1500, -150, 150); d_rest(s);
        d_roll(s, 3000, -150); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) + s.count(FeedbackKind::DELIVERY_LONG) + s.count(FeedbackKind::DELIVERY_OK) == 0);
        d_roll(s, 3400); d_ease(s, 150, 600); d_rest(s);       // a real drive still counts from zero
        CHECK(s.run.phase() == Phase::COMPLETED && s.last.stars == 3);
    }
    {   // reversing during a drive takes distance back
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 3400); d_roll(s, 1700, -150); d_rest(s);      // 60 cm forward, 30 cm back: 30 cm net
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1 && s.count(FeedbackKind::DELIVERY_OK) == 0);
    }
    {   // a short pause is not a stop: the drive goes on; a real stop ends it
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 1500); d_rest(s, 200); d_roll(s, 1900); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 0 && s.count(FeedbackKind::DELIVERY_OK) == 1);
    }
    {   // a stalled loop does not invent distance
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 800); s.now += 60000; d_roll(s, 800); d_rest(s);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) + s.count(FeedbackKind::DELIVERY_OK) + s.count(FeedbackKind::DELIVERY_LONG) == 1);
        CHECK(s.count(FeedbackKind::DELIVERY_SHORT) == 1);
    }
    {   // help: nudge at 20 s, example at 40 s, never the answer; driving restarts the ladder
        Sim s; s.intro(MissionId::M1_4);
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
        Sim t; t.intro(MissionId::M1_4); d_roll(t, 5500); d_rest(t);
        CHECK(t.count(FeedbackKind::DELIVERY_LONG) == 1);
        t.hold(19000, 0, 0);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 0);
        t.hold(2000, 0, 0);
        CHECK(t.count(FeedbackKind::HINT_NUDGE) == 1);
    }
    {   // checkride: the star opens Adventure 2; cancel and a child switch leave nothing
        Sim s; s.intro(MissionId::M1_4);
        d_roll(s, 2000);
        const StepResult r = s.run.cancel(s.now);
        CHECK(r.phase == Phase::CANCELLED && r.stopMotion);
        s.hold(2000, 0, 0);
        CHECK(s.store.commits == 0);
        Sim t; t.intro(MissionId::M1_4);
        d_roll(t, 3000); t.prof.active_ = 1; t.tick(0, 0);
        CHECK(t.run.phase() == Phase::CANCELLED && t.store.commits == 0);
        Sim u; u.intro(MissionId::M1_4); d_roll(u, 3400); d_rest(u);
        ProgressView v; u.store.read(101, 1, v);
        CHECK(progression::unlocked(MissionId::M2_1, v.bestStars));
    }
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
    Candidate c; c.key = done; c.stars = 1; c.expectedRevision = 1;
    CHECK(sim.commit(c).status == CommitStatus::ALREADY_APPLIED);          // same key again: no second award
    CHECK(sim.read(1, 1, v) && v.revision == 1);
    c.key.attemptId = 99; c.stars = 3; c.expectedRevision = 0;
    CHECK(sim.commit(c).status == CommitStatus::CONFLICT);                 // stale revision
    c.expectedRevision = 1;
    CHECK(sim.commit(c).status == CommitStatus::COMMITTED && sim.read(1, 1, v) && v.bestStars[0] == 3);
    c.key.attemptId = 100; c.stars = 1; c.expectedRevision = 2;
    CHECK(sim.commit(c).status == CommitStatus::COMMITTED && sim.read(1, 1, v) && v.bestStars[0] == 3); // never lowered
    c.key.attemptId = 101; c.stars = 0; c.expectedRevision = 3;
    CHECK(sim.commit(c).status == CommitStatus::FAILED);                   // nothing to award
    CHECK(sim.allocateAttemptId() != sim.allocateAttemptId());
}

int main()
{
    happy_path();
    actions_must_be_real();
    missing_action_hints();
    spin_bonus();
    cancel_leaves_no_trace();
    switching_child();
    commit_trouble();
    begin_rules();
    progression_rules();
    drive_gating();
    go_and_stop();
    parking();
    delivery();
    sim_profiles_behave();
    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("mission engine tests passed\n");
    return 0;
}
