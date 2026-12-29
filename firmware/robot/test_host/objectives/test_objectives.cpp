// Missions played through MissionRunner into the durable profile store and read back through companion sync.
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <vector>

#include "games/missions/MissionRunner.h"
#include "games/missions/Progression.h"
#include "games/missions/adventure1/Adventure1Config.h"
#include "games/missions/adventure3/Adventure3Config.h"
#include "profiles/CompanionSync.h"
#include "profiles/MissionStore.h"
#include "storage/ProfileBanks.h"

using namespace mission;
using profiles::ProfileState;
using namespace profile_storage;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

constexpr uint8_t DONE = OBJECTIVE_COMPLETION, OTHER = OBJECTIVE_ANOTHER, BONUS = OBJECTIVE_BONUS;
constexpr uint32_t A = 11, B = 22;

struct Banks final : BankFiles {
    std::vector<uint8_t> bytes[2];
    BankRead read(unsigned bank, uint8_t* out, size_t capacity, size_t& length) override {
        length = bytes[bank].size();
        if (!length) return BankRead::Missing;
        if (capacity < length) return BankRead::Error;
        memcpy(out, bytes[bank].data(), length);
        return BankRead::Present;
    }
    bool write(unsigned bank, size_t offset, const uint8_t* data, size_t length) override {
        if (bytes[bank].size() < offset + length) bytes[bank].resize(offset + length);
        memcpy(bytes[bank].data() + offset, data, length);
        return true;
    }
};

// As main.cpp's adapter.
struct Source final : profiles::SyncSource {
    profiles::MissionStore& store;
    explicit Source(profiles::MissionStore& s) : store(s) {}
    bool robotId(uint32_t& id) override {
        uint32_t generation, profile;
        uint64_t revision;
        return store.companionSelection(id, generation, revision, profile);
    }
    profiles::SyncRead head(uint32_t r, profiles::SyncCursor& out) override { return store.syncHead(r, out); }
    profiles::SyncRead changes(profiles::SyncCursor c, profiles::MissionChanges& out) override { return store.syncChanges(c, out); }
    profiles::SyncRead snapshot(uint32_t r, uint32_t g, profiles::SyncSnapshot& out) override { return store.syncSnapshot(r, g, out); }
    profiles::CloudResult confirmCloud(profiles::SyncCursor) override { return profiles::CloudResult::Confirmed; }
    profiles::SyncRead cloudHead(uint32_t r, profiles::SyncCursor& out) override { return store.syncCloudHead(r, out); }
};

struct Synced { bool found = false, snapshot = false; uint64_t revision = 0, through = 0; uint8_t stars = 0, marks = 0; };

struct Robot {
    Banks& files;
    ProfileBanks banks{files};
    profiles::MissionStore store{banks};
    Source source{store};
    profiles::CompanionSync sync{source};
    MissionRunner run;
    Ms now = 1000;
    StepResult last;
    std::vector<Feedback> log;

    explicit Robot(Banks& f) : files(f) {
        CHECK(store.begin());
        store.service();
        run.begin(&store, &store);
    }
    uint8_t card(uint32_t child) const { return child == A ? 12 : 13; }
    void select(uint32_t child) {
        if (store.active().profileId == child) return;
        CHECK(store.selectLinkedCard(card(child)) == profiles::MissionStore::Selection::Pending);
        store.service();
        profiles::MissionStore::Selection result;
        CHECK(store.takeSelectionResult(result) && result == profiles::MissionStore::Selection::Selected);
    }
    void observe(const Observation& o) {
        now += 20;
        last = run.step(now, o);
        for (uint8_t i = 0; i < last.feedbackCount; ++i) log.push_back(last.feedback[i]);
    }
    void tick(int l, int r, int cm = -1, int yaw = 0) {
        Observation o;
        o.leftOut = (int16_t)l; o.rightOut = (int16_t)r; o.distanceCm = (int16_t)cm;
        o.yawValid = true; o.yawRateDps = (int16_t)yaw;
        observe(o);
    }
    void hold(unsigned ms, int l, int r, int cm = -1, int yaw = 0) { for (unsigned t = 0; t < ms; t += 20) tick(l, r, cm, yaw); }
    void start(MissionId m) {
        log.clear();
        MissionRunner::BeginResult began = run.startAttempt(m, now);
        if (began == MissionRunner::BeginResult::STORE_ERROR) {  // attempt numbers being reserved: ask again
            store.service();
            began = run.startAttempt(m, now);
        }
        CHECK(began == MissionRunner::BeginResult::OK);
        hold(1200, 0, 0);
        CHECK(run.phase() == Phase::RUNNING);
    }
    void saved() {
        CHECK(run.phase() == Phase::EVALUATING);
        store.service();
        tick(0, 0);
        CHECK(run.phase() == Phase::COMPLETED);
    }
    int count(FeedbackKind k) const { int n = 0; for (auto& f : log) n += f.kind == k; return n; }

    // ---- Adventure 1
    void zoom(bool backwardFirst, bool spin) {
        start(MissionId::M1_1);
        const int first = backwardFirst ? -150 : 150;
        hold(400, first, first);
        if (spin) hold(2200, -150, 150, -1, 180);
        hold(400, -first, -first); hold(400, -150, 150); hold(400, 150, -150); hold(320, 0, 0);
        saved();
    }
    // direction and success of each round until five are clean
    void goStop(std::initializer_list<int> script) {
        start(MissionId::M1_2);
        std::vector<int> rounds(script);
        size_t round = 0, seen = log.size();
        int out = 0, wanted = 0;
        Ms at = now;
        bool go = false;
        for (int t = 0; t < 400000 && run.phase() == Phase::RUNNING; t += 20) {
            tick(out, out);
            for (; seen < log.size(); ++seen) {
                if (log[seen].kind == FeedbackKind::SIGNAL_GO) { wanted = round < rounds.size() ? rounds[round] : 1; ++round; go = true; at = now; }
                if (log[seen].kind == FeedbackKind::SIGNAL_STOP) { go = false; at = now; }
            }
            out = (go ? now - at >= 400 : now - at < 300 && round) ? 150 * wanted : 0;
        }
        saved();
    }
    void approach(bool creep) {
        for (int cm = 60; cm > 40; --cm) tick(120, 120, cm);
        hold(300, 0, 0, 40);
        if (creep)
            for (int d : {24, 20, 15}) { hold(320, 120, 120, d); hold(200, 0, 0, d - 4); }
        else
            for (int cm = 40; cm > 10; --cm) tick(120, 120, cm);
        hold(cfg::PARK_HOLD_MS + 300, 0, 0, 10);
    }
    void park(bool creep, bool twice) {
        start(MissionId::M1_3);
        approach(creep);
        if (twice) {
            for (int cm = 10; cm < 40; ++cm) tick(-120, -120, cm);
            hold(600, 0, 0, 40);
            approach(false);
        } else
            hold(cfg::PARK_LEAVE_WAIT_MS + 200, 0, 0, 10);
        saved();
    }
    void deliver(bool stopForLights, bool gentle) {
        start(MissionId::M1_4);
        unsigned driven = 0;
        for (; !count(FeedbackKind::DELIVERY_CUE); driven += 20) tick(150, 150);
        if (stopForLights) { hold(400, 0, 0); CHECK(count(FeedbackKind::DELIVERY_CUE_STOP) == 1); }
        for (; driven < 3300; driven += 20) tick(150, 150);
        if (gentle) for (int o = 145; o > 0; o -= 5) tick(o, o);
        for (int t = 0; t < 600 && run.phase() == Phase::RUNNING; t += 20) tick(0, 0);
        saved();
    }
    // ---- Adventure 2: cards as the robot reports them
    void send(CardEvent::Kind k, uint8_t code = 0, bool yes = false) {
        Observation o;
        o.card.kind = k; o.card.code = code; o.card.yes = yes;
        observe(o);
    }
    void runCards(const uint8_t* p, uint8_t n, uint8_t secret = 0) {
        Observation o;
        o.card.kind = CardEvent::Kind::RUN_DONE;
        CardRun& r = o.card.run;
        r.count = r.done = n; r.secret = secret;
        int row = 3, col = 1, heading = 0;
        r.path[r.pathLen++] = 14;
        for (uint8_t i = 0; i < n; ++i) {
            r.steps[i] = p[i];
            if (p[i] == adv2::LEFT) heading = (heading + 3) % 4;
            if (p[i] == adv2::RIGHT) heading = (heading + 1) % 4;
            if (p[i] != adv2::FORWARD) continue;
            row += heading == 0 ? -1 : heading == 2 ? 1 : 0;
            col += heading == 1 ? 1 : heading == 3 ? -1 : 0;
            CHECK(row >= 0 && row < 4 && col >= 0 && col < 4);
            r.path[r.pathLen++] = (uint8_t)(row * 4 + col + 1);
        }
        observe(o);
    }
    void go(std::initializer_list<uint8_t> cards) {
        send(CardEvent::Kind::CLEAR);
        for (uint8_t c : cards) send(CardEvent::Kind::ADD, c);
        runCards(cards.begin(), (uint8_t)cards.size());
    }
    void guess(uint8_t secret, bool right) {
        uint8_t p[adv2::kMaxSteps];
        const uint8_t n = adv2::secretProgram(secret, p);
        runCards(p, n, secret);
        CHECK(log.back().kind == FeedbackKind::CARD_SECRET && log.back().arg == (secret + 1) % adv2::kSecrets);
        send(CardEvent::Kind::ANSWER, 0, right);
    }
    void leave() { CHECK(run.phase() == Phase::RUNNING); send(CardEvent::Kind::LEAVE); saved(); }

    // ---- Adventure 3: ELXIE's own wheels, the front sensor and the rule events as Bat Ears reports them
    void sense(SenseEvent::Kind k, RuleAction a = RuleAction::NONE, bool yes = false) {
        Observation o;
        o.selfDriving = true;
        o.sense.kind = k; o.sense.action = a; o.sense.yes = yes;
        observe(o);
    }
    void roll(unsigned ms, int wheels, int cm = -1) {
        for (unsigned t = 0; t < ms; t += 20) {
            Observation o;
            o.selfDriving = true;
            o.leftOut = o.rightOut = (int16_t)wheels; o.distanceCm = (int16_t)cm;
            observe(o);
        }
    }
    void hand() { roll(400, 46); roll(800, 0, 15); roll(400, 0); }  // rolls, stops for a hand, hand goes
    void rule(RuleAction a) { sense(SenseEvent::Kind::RULE_SET, a); }
    void fire(RuleAction a) { roll(500, 0); sense(SenseEvent::Kind::RULE_FIRED, a); }
    // Plays 3.x up to the win and leaves, or on to the bonus, which ends the attempt.
    void seeing(MissionId m, bool bonus) {
        start(m);
        switch (m) {
            case MissionId::M3_1: for (int i = 0; i < cfg::PEEKABOO_WIN; ++i) hand(); break;
            case MissionId::M3_2: for (int i = 0; i < cfg::FREEZE_ROUNDS * (bonus ? 2 : 1); ++i) hand(); break;
            case MissionId::M3_3: rule(RuleAction::STOP); fire(RuleAction::STOP); if (bonus) fire(RuleAction::STOP); break;
            case MissionId::M3_4: {
                static const RuleAction kFit[] = {RuleAction::BACK, RuleAction::STOP, RuleAction::HAPPY, RuleAction::STOP, RuleAction::GO};
                for (int solved = 0; solved < cfg::STORY_SCENES; ++solved) {
                    int scene = -1;
                    for (auto& f : log) if (f.kind == FeedbackKind::SCENE_NEXT) scene = f.arg;
                    CHECK(scene >= 0 && scene < SCENE_COUNT);
                    if (!bonus && !solved) { rule(RuleAction::FACE); fire(RuleAction::FACE); }  // a wrong first try
                    rule(kFit[scene]); fire(kFit[scene]);
                    if (!log.empty() && log.back().kind == FeedbackKind::SENSE_ASK) sense(SenseEvent::Kind::ANSWER);
                }
                break;
            }
            default:
                rule(RuleAction::BEEP);
                for (int i = 0; i < cfg::GUARD_WIN; ++i) fire(RuleAction::BEEP);
                if (bonus) roll(cfg::GUARD_BONUS_MS, 0);
        }
        if (bonus && (m == MissionId::M3_1 || m == MissionId::M3_3)) sense(SenseEvent::Kind::ANSWER, RuleAction::NONE, true);
        if (!bonus) { CHECK(run.phase() == Phase::RUNNING); sense(SenseEvent::Kind::LEAVE); }
        saved();
    }

    // ---- what is stored and what the app receives
    uint8_t marks(uint32_t child, MissionId m) {
        const auto* s = store.stateView();
        for (auto& c : s->children) if (c.id == child) {
            const unsigned i = (uint8_t)m - 1;
            CHECK(c.progress.bestStars[i] == objectiveStars(c.evidence[i]));
            return (uint8_t)c.evidence[i];
        }
        return 0xff;
    }
    Synced pull(uint32_t child, MissionId m, uint64_t since = 0) {
        static const char* const names[] = {"1.1", "1.2", "1.3", "1.4", "2.1", "2.2", "2.3", "2.4", "2.5", "2.6",
                                            "3.1", "3.2", "3.3", "3.4", "3.5",
                                            "4.1", "4.2", "4.3", "4.4", "4.5", "4.6", "4.7"};
        product::SyncManifest manifest;
        const product::SyncCursorIn cursor{child, since};
        CHECK(sync.begin(since != 0, since ? 1 : 0, &cursor, since ? 1 : 0, manifest) == product::SyncStatus::OK);
        Synced out;
        out.through = manifest.throughRevision;
        for (uint8_t c = 0; c < manifest.profileCount; ++c)
            for (uint32_t i = 0; i < manifest.profiles[c].recordCount; ++i) {
                product::SyncRecord r;
                CHECK(sync.page(manifest.syncId, manifest.profiles[c].profileId, i, r) == product::SyncStatus::OK);
                if (manifest.profiles[c].profileId != child || strcmp(r.missionId, names[(uint8_t)m - 1])) continue;
                out.found = true;
                out.snapshot = manifest.profiles[c].snapshot;
                out.revision = r.revision;
                out.stars = r.bestStars;
                out.marks = (uint8_t)((r.completion ? DONE : 0) | (r.anotherApproach ? OTHER : 0) | (r.bonus ? BONUS : 0));
            }
        CHECK(sync.finish(manifest.syncId) == product::SyncStatus::OK);
        return out;
    }
    uint64_t revision() { profiles::SyncCursor c; CHECK(store.syncHead(100, c) == profiles::SyncRead::Ok); return c.revision; }
};

static ProfileState twoChildren() {
    profiles::ProfileDirectory d;
    CHECK(d.restore({100, 1}) && d.link(A, 12, "Maya") && d.link(B, 13, "Arun") && d.selectCard(12));
    return d.snapshot();
}

// First attempt of each mission: completion and one more objective (the bonus first wherever that is possible).
static uint8_t firstPlay(Robot& r, MissionId m) {
    using namespace adv2;
    switch (m) {
        case MissionId::M1_1: r.zoom(false, true); return DONE | BONUS;
        case MissionId::M1_2: r.goStop({}); return DONE | BONUS;
        case MissionId::M1_3: r.park(false, true); return DONE | BONUS;
        case MissionId::M1_4: r.deliver(false, true); return DONE | BONUS;
        case MissionId::M2_1: r.start(m); r.go({SPIN, BEEP, HAPPY}); r.go({SPIN, BEEP, HAPPY, BEEP, SPIN}); r.saved(); return DONE | BONUS;
        case MissionId::M2_2:
            r.start(m); r.go({BEEP, HAPPY}); r.send(CardEvent::Kind::OOPS); r.go({HAPPY, BEEP});
            CHECK(r.run.phase() == Phase::RUNNING);
            r.go({BEEP, SPIN}); r.go({SPIN, BEEP}); r.saved(); return DONE | BONUS;
        case MissionId::M2_3: r.start(m); r.go({HAPPY, FORWARD, FORWARD, FORWARD, HAPPY}); r.saved(); return DONE | BONUS;
        case MissionId::M2_4: r.start(m); r.guess(0, false); r.guess(1, true); r.leave(); return DONE | OTHER;
        case MissionId::M2_5:
            r.start(m); r.go({FORWARD, FORWARD, LEFT, FORWARD}); r.go({LEFT, FORWARD, RIGHT, FORWARD, FORWARD, }); r.saved();
            return DONE | OTHER | BONUS;
        default: r.start(m); r.go({RIGHT, FORWARD, LEFT, FORWARD, BEEP}); r.leave(); return DONE | OTHER;
    }
}
// A later attempt that brings what is still missing.
static void secondPlay(Robot& r, MissionId m) {
    using namespace adv2;
    switch (m) {
        case MissionId::M1_1: r.zoom(true, false); break;
        case MissionId::M1_2: r.goStop({1, -1, 0, 1, 1, 0, 1}); break;
        case MissionId::M1_3: r.park(true, false); break;
        case MissionId::M1_4: r.deliver(true, false); break;
        case MissionId::M2_1: r.start(m); r.go({SPIN, BEEP, BEEP}); r.leave(); break;
        case MissionId::M2_2:
            r.start(m); r.go({BEEP, HAPPY, SPIN, BEEP, HAPPY}); r.send(CardEvent::Kind::OOPS); r.go({HAPPY, BEEP, SPIN, HAPPY, BEEP});
            r.leave(); break;
        case MissionId::M2_3: r.start(m); r.go({FORWARD, FORWARD, FORWARD, HAPPY}); r.leave(); break;
        case MissionId::M2_4: r.start(m); r.guess(0, true); r.guess(1, true); r.saved(); break;
        case MissionId::M2_5: r.start(m); r.go({LEFT, FORWARD, RIGHT, FORWARD, FORWARD}); r.leave(); break;
        default: r.start(m); r.go({RIGHT, FORWARD, LEFT, FORWARD, HAPPY}); r.saved(); break;
    }
}

static void all_missions() {
    Banks files;
    { ProfileBanks banks(files); CHECK(banks.initialize(twoChildren())); }
    auto robot = std::make_unique<Robot>(files);
    for (uint8_t id = 1; id <= 10; ++id) {
        const auto m = static_cast<MissionId>(id);
        const uint8_t first = firstPlay(*robot, m);
        CHECK(robot->last.stars == objectiveStars(first) && robot->marks(A, m) == first);
        const Synced one = robot->pull(A, m);
        CHECK(one.found && one.snapshot && one.marks == first && one.stars == objectiveStars(first));

        robot = std::make_unique<Robot>(files);  // power off and on between the attempts
        CHECK(robot->marks(A, m) == first);
        const uint64_t before = robot->revision();
        secondPlay(*robot, m);
        CHECK(robot->marks(A, m) == OBJECTIVE_MASK);
        CHECK(robot->log.back().kind == FeedbackKind::CELEBRATE && robot->log.back().arg == 3);
        const Synced two = robot->pull(A, m, before);  // the app's cursor: only this mission comes, newer
        CHECK(two.found && !two.snapshot && two.revision > before && two.marks == OBJECTIVE_MASK && two.stars == 3);

        secondPlay(*robot, m);  // again: nothing more to win, nothing lost
        CHECK(robot->marks(A, m) == OBJECTIVE_MASK && robot->pull(A, m).stars == 3);
        CHECK(robot->marks(B, m) == 0 && !robot->pull(B, m).found);
        if (failures) { printf("  in mission %u\n", id); return; }
    }
    // The other child starts from nothing: A's opening move, dance and celebration are not theirs.
    robot->select(B);
    CHECK(robot->run.startAttempt(MissionId::M1_2, robot->now) == MissionRunner::BeginResult::LOCKED);
    robot->zoom(true, false);
    CHECK(robot->marks(B, MissionId::M1_1) == DONE && robot->marks(A, MissionId::M1_1) == OBJECTIVE_MASK);
    robot->zoom(true, false);
    CHECK(robot->marks(B, MissionId::M1_1) == DONE);
    robot->zoom(false, false);
    CHECK(robot->marks(B, MissionId::M1_1) == (DONE | OTHER) && robot->pull(B, MissionId::M1_1).stars == 2);
    CHECK(robot->pull(A, MissionId::M1_1).stars == 3);
}

// 3.1-3.5: the win and the bonus are saved, survive a power cycle, reach the app and stay with the child
// who earned them. The second star has no rule yet, so two stars are the most a child can have.
static void seeing_missions() {
    Banks files;
    auto state = twoChildren();
    for (auto& child : state.children)
        for (unsigned i = 0; i < 10; ++i) {
            if (child.id == B && i == 9) break;  // B still has to win 2.6
            child.progress.bestStars[i] = 1;
            child.evidence[i] = DONE;
        }
    { ProfileBanks banks(files); CHECK(banks.initialize(state)); }
    auto robot = std::make_unique<Robot>(files);
    for (uint8_t id = 11; id <= 15; ++id) {
        const auto m = static_cast<MissionId>(id);
        if (id < 15) CHECK(robot->run.startAttempt(static_cast<MissionId>(id + 1), robot->now) == MissionRunner::BeginResult::LOCKED);
        robot->seeing(m, false);
        CHECK(robot->last.stars == 1 && robot->marks(A, m) == DONE);
        const Synced one = robot->pull(A, m);
        CHECK(one.found && one.marks == DONE && one.stars == 1);

        robot = std::make_unique<Robot>(files);  // power off and on
        CHECK(robot->marks(A, m) == DONE);
        const uint64_t before = robot->revision();
        robot->seeing(m, true);
        CHECK(robot->marks(A, m) == (DONE | BONUS));
        CHECK(robot->log.back().kind == FeedbackKind::CELEBRATE && robot->log.back().arg == 2);
        const Synced two = robot->pull(A, m, before);
        CHECK(two.found && !two.snapshot && two.revision > before && two.marks == (DONE | BONUS) && two.stars == 2);

        robot->seeing(m, false);  // a plainer replay takes nothing away
        CHECK(robot->marks(A, m) == (DONE | BONUS) && robot->marks(B, m) == 0 && !robot->pull(B, m).found);
        if (failures) { printf("  in mission %u\n", id); return; }
    }
    robot->select(B);  // the other child: own locks, own stars
    CHECK(robot->run.startAttempt(MissionId::M3_1, robot->now) == MissionRunner::BeginResult::LOCKED);
    using namespace adv2;
    robot->start(MissionId::M2_6); robot->go({RIGHT, FORWARD, LEFT, FORWARD}); robot->leave();
    robot->seeing(MissionId::M3_1, false);
    CHECK(robot->marks(B, MissionId::M3_1) == DONE && robot->marks(A, MissionId::M3_1) == (DONE | BONUS));
    // Changing the child during play saves nothing for either of them.
    robot->start(MissionId::M3_1);
    robot->hand();
    robot->select(A);
    robot->roll(40, 0);
    CHECK(robot->run.phase() == Phase::CANCELLED);
    CHECK(robot->marks(B, MissionId::M3_1) == DONE && robot->marks(A, MissionId::M3_1) == (DONE | BONUS));
    Robot again(files);
    CHECK(again.marks(A, MissionId::M3_5) == (DONE | BONUS) && again.marks(B, MissionId::M3_1) == DONE);
}

// The second stars of Adventures 3 and 4: saved, synced, and kept by a later plain win.
static void second_stars_persistence() {
    Banks files;
    auto state = twoChildren();
    for (size_t i = 0; i < 21; ++i) { state.children[0].progress.bestStars[i] = 1; state.children[0].evidence[i] = DONE; }
    { ProfileBanks banks(files); CHECK(banks.initialize(state)); }
    uint64_t before;
    {
        Robot robot(files);
        before = robot.revision();
        robot.start(MissionId::M3_1);
        robot.roll(400, 46); robot.roll(3200, 0, 15); robot.roll(400, 0);
        robot.hand(); robot.hand();
        robot.sense(SenseEvent::Kind::LEAVE);
        robot.saved();
        robot.start(MissionId::M4_7);
        const auto run = [&](RoadEnd how) {
            Observation o;
            o.roadEvent.kind = RoadEvent::Kind::START; o.roadEvent.speed = 1;
            robot.observe(o);
            o.roadEvent.kind = RoadEvent::Kind::END; o.roadEvent.end = how; o.roadEvent.followMs = 3000;
            robot.observe(o);
        };
        run(RoadEnd::BLOCKED); run(RoadEnd::FINISH);
        Observation leave;
        leave.roadEvent.kind = RoadEvent::Kind::LEAVE;
        robot.observe(leave);
        robot.saved();
        robot.seeing(MissionId::M3_1, false);
    }
    Robot again(files);
    for (MissionId m : {MissionId::M3_1, MissionId::M4_7}) {
        const Synced got = again.pull(A, m, before);
        CHECK(again.marks(A, m) == (DONE | OTHER) && got.found && got.marks == (DONE | OTHER) && got.stars == 2);
        CHECK(again.marks(B, m) == 0);
    }
}

static void road_checkride_persistence() {
    Banks files;
    auto state = twoChildren();
    constexpr auto checkride = MissionId::M4_7;
    constexpr size_t checkrideIndex = static_cast<uint8_t>(checkride) - 1;
    for (size_t i = 0; i < checkrideIndex; ++i) {
        state.children[0].progress.bestStars[i] = 1;
        state.children[0].evidence[i] = DONE;
    }
    state.children[0].petScore = 42;
    { ProfileBanks banks(files); CHECK(banks.initialize(state)); }

    const auto play = [&](Robot& robot, uint8_t curves) {
        robot.start(checkride);
        Observation start;
        start.roadEvent.kind = RoadEvent::Kind::START;
        start.roadEvent.speed = 1;
        robot.observe(start);
        robot.hold(3000, 0, 0);
        Observation finish;
        finish.roadEvent.kind = RoadEvent::Kind::END;
        finish.roadEvent.end = RoadEnd::FINISH;
        finish.roadEvent.followMs = 3000;
        finish.road.curves = curves;
        robot.observe(finish);
        if (curves == 0) {
            CHECK(robot.run.phase() == Phase::RUNNING);
            Observation leave;
            leave.roadEvent.kind = RoadEvent::Kind::LEAVE;
            robot.observe(leave);
        }
        robot.saved();
    };

    uint64_t beforeBonus;
    {
        Robot robot(files);
        play(robot, 0);
        CHECK(robot.marks(A, checkride) == DONE && robot.marks(B, checkride) == 0);
        beforeBonus = robot.revision();
    }
    {
        Robot robot(files);
        CHECK(robot.marks(A, checkride) == DONE);
        play(robot, 3);
        const Synced update = robot.pull(A, checkride, beforeBonus);
        CHECK(update.found && !update.snapshot && update.stars == 2 && update.marks == (DONE | BONUS));
        play(robot, 0);
        CHECK(robot.marks(A, checkride) == (DONE | BONUS));
        robot.select(B);
        CHECK(robot.run.startAttempt(MissionId::M4_1, robot.now) == MissionRunner::BeginResult::LOCKED);
    }
    Robot reopened(files);
    CHECK(reopened.store.active().profileId == B);
    CHECK(reopened.marks(A, checkride) == (DONE | BONUS) && reopened.marks(B, checkride) == 0);
    CHECK(!reopened.pull(B, checkride).found);
    CHECK(reopened.store.stateView()->children[0].petScore == 47);
    CHECK(reopened.marks(A, MissionId::M3_5) == DONE);
}

// ---- saves of the earlier firmware
static uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t crc = UINT32_MAX;
    while (n--) { crc ^= *p++; for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320u : 0); }
    return ~crc;
}
// Rewrites a committed bank as version 4: the same record without the fields added in version 5.
static void asVersion4(std::vector<uint8_t>& b) {
    constexpr size_t added = 2 * (MISSION_COUNT * 2 + 4);
    b.resize(b.size() - added);
    const uint16_t body = (uint16_t)((b[7] | b[8] << 8) - added);
    b[5] = 4; b[6] = 0; b[7] = (uint8_t)body; b[8] = (uint8_t)(body >> 8);
    const uint32_t crc = crc32(b.data() + 1, b.size() - 5);
    for (int i = 0; i < 4; ++i) b[b.size() - 4 + i] = (uint8_t)(crc >> (8 * i));
}
static Banks oldSave(ProfileState state) {
    Banks files;
    ProfileBanks banks(files);
    CHECK(banks.initialize(state) && banks.save(state));
    asVersion4(files.bytes[0]);
    asVersion4(files.bytes[1]);
    return files;
}

static void legacy_saves() {
    struct Case { MissionId id; uint8_t stars; uint32_t evidence; uint8_t newStars; uint32_t newEvidence; bool review; };
    const Case a[] = {
        {MissionId::M1_1, 3, 3, 2, 5, false},  // bonus stored as bit 2 (until 2026-12-22)
        {MissionId::M1_2, 3, 7, 2, 5, false},  // the bonus won under both numberings
        {MissionId::M1_3, 3, 5, 2, 5, false},  // bonus stored as bit 4
        {MissionId::M1_4, 1, 1, 1, 1, false},
        {MissionId::M2_1, 3, 5, 2, 5, false},
        {MissionId::M2_2, 3, 3, 3, 3, true},   // no released firmware could save this: left alone
        {MissionId::M2_3, 3, 5, 2, 5, true},   // Happy last: which objective it is today is unknown
        {MissionId::M2_4, 3, 0, 3, 0, true},   // stars without evidence
        {MissionId::M2_5, 2, 5, 2, 5, true},   // two stars were never awarded
        {MissionId::M2_6, 1, 1, 1, 1, false},
    };
    auto state = twoChildren();
    state.syncRevision = 40;
    state.cloudAckRevision = 40;
    for (auto& c : a) {
        state.children[0].progress.bestStars[(uint8_t)c.id - 1] = c.stars;
        state.children[0].evidence[(uint8_t)c.id - 1] = c.evidence;
    }
    state.children[0].progress.revision = 9;
    state.children[1].progress.bestStars[0] = 1;
    state.children[1].evidence[0] = 1;
    state.children[1].progress.revision = 2;
    Banks files = oldSave(state);

    const auto check = [&](const ProfileState& s) {
        uint32_t review = 0;
        for (auto& c : a) {
            const unsigned i = (uint8_t)c.id - 1;
            if (c.review) review |= 1u << i;
            CHECK(s.children[0].progress.bestStars[i] == c.newStars && s.children[0].evidence[i] == c.newEvidence);
        }
        CHECK(s.children[0].reviewMissions == review && s.children[1].reviewMissions == 0);
        CHECK(s.children[0].progress.revision == 10 && s.children[1].progress.revision == 2 && s.syncRevision == 41);
        CHECK(s.children[1].progress.bestStars[0] == 1 && s.children[1].evidence[0] == 1);
    };
    for (int boot = 0; boot < 2; ++boot) {  // the same answer until it is stored
        ProfileBanks banks(files);
        ProfileState s;
        CHECK(banks.load(s) == LoadResult::Ready);
        check(s);
    }
    Robot robot(files);  // the first boot stores it with the attempt reservation
    check(*robot.store.stateView());
    { ProfileBanks banks(files); ProfileState s; CHECK(banks.load(s) == LoadResult::Ready); check(s); }

    // An app that was up to date gets a newer full view with the corrected record.
    const Synced fixed = robot.pull(A, MissionId::M1_1, 40);
    CHECK(fixed.found && fixed.snapshot && fixed.through == 41 && fixed.revision == 41 && fixed.stars == 2 && fixed.marks == (DONE | BONUS));

    // The first successful run after the change is the one later runs are compared with.
    robot.zoom(false, false);
    CHECK(robot.marks(A, MissionId::M1_1) == (DONE | BONUS));
    robot.zoom(true, false);
    CHECK(robot.marks(A, MissionId::M1_1) == OBJECTIVE_MASK && robot.pull(A, MissionId::M1_1).stars == 3);
    // A record under review never loses stars, and real objectives still add up.
    using namespace adv2;
    robot.start(MissionId::M2_4); robot.guess(0, true); robot.leave();
    const auto* s = robot.store.stateView();
    CHECK(s->children[0].progress.bestStars[7] == 3 && s->children[0].evidence[7] == (DONE | OTHER));

    // A clean version 5 record with all three objectives is not taken for an old one.
    Robot again(files);
    CHECK(again.marks(A, MissionId::M1_1) == OBJECTIVE_MASK);

    // Nothing to correct: no new revision.
    auto plain = twoChildren();
    plain.syncRevision = 5;
    plain.children[0].progress.bestStars[0] = 1;
    plain.children[0].evidence[0] = 1;
    Banks quiet = oldSave(plain);
    ProfileBanks banks(quiet);
    ProfileState out;
    CHECK(banks.load(out) == LoadResult::Ready && out.syncRevision == 5 && !out.children[0].reviewMissions);
}

int main() {
    all_missions();
    seeing_missions();
    road_checkride_persistence();
    second_stars_persistence();
    legacy_saves();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("Star objective tests passed\n");
}
