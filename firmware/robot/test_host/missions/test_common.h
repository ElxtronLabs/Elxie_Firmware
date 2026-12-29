// Shared by the mission tests: two in-memory children, a progress store with injectable trouble, and Sim.
#pragma once
#include <cstdio>
#include <map>
#include <vector>
#include "MissionRunner.h"
#include "Progression.h"
#include "SimProfiles.h"

using namespace mission;
inline int fails = 0;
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
    struct Child { uint32_t revision = 0; uint8_t best[MISSION_COUNT] = {}; uint8_t evidence[MISSION_COUNT] = {}; uint16_t memory[MISSION_COUNT] = {}; std::vector<AttemptKey> applied; };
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
        for (uint8_t i = 0; i < MISSION_COUNT; i++) { out.bestStars[i] = c.best[i]; out.memory[i] = c.memory[i]; }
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
        CHECK(validObjectives(cand.evidence) && cand.stars == objectiveStars(cand.evidence));
        c.evidence[i] |= cand.evidence;
        if (objectiveStars(c.evidence[i]) > c.best[i]) c.best[i] = objectiveStars(c.evidence[i]); // (tests seed best alone)
        if (!c.memory[i]) c.memory[i] = cand.memory;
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

// One function per adventure; each covers that adventure's missions end to end.
void run_adventure1_tests();
void run_adventure2_tests();
void run_adventure3_tests();
void run_adventure4_tests();
