#include "Ports.h"

#include <cassert>
#include <initializer_list>

using namespace mission;

// Host-only example of one outstanding write. No durable storage or game rules.
class TwoChildren final : public ProfilePort, public ProgressPort {
    ProgressView views[2]{};
    ProfileInfo current{};
    uint32_t nextId = 1;
    uint32_t issued = 0;
    Candidate pending{};
    Candidate receipt{};
    bool replyReady = false;

    static bool sameResult(const Candidate& a, const Candidate& b) {
        return a.key.robotId == b.key.robotId && a.key.generation == b.key.generation &&
               a.key.profileId == b.key.profileId && a.key.attemptId == b.key.attemptId &&
               a.key.missionId == b.key.missionId && a.stars == b.stars &&
               a.evidence == b.evidence;
    }

public:
    unsigned writes = 0;

    void select(uint32_t id) {
        assert(!pending.key.attemptId);
        assert(id == 101 || id == 202);
        current = {true, 42, 7, id};
        issued = 0;
    }

    void beginSwitch() {
        current.valid = false;
        issued = 0;
    }

    ProfileInfo active() override { return current; }

    uint32_t allocateAttemptId() override {
        if (!current.valid || pending.key.attemptId) return 0;
        issued = nextId++;
        return issued;
    }

    bool read(uint32_t id, uint32_t generation, ProgressView& out) override {
        if (!current.valid || id != current.profileId || generation != current.generation)
            return false;
        out = views[id == 101 ? 0 : 1];
        return true;
    }

    CommitReply commit(const Candidate& c) override {
        const auto& k = c.key;
        if (!k.attemptId || k.missionId == MissionId::NONE || static_cast<uint8_t>(k.missionId) > MISSION_COUNT ||
            c.stars < 1 || c.stars > 3) return {CommitStatus::FAILED};
        if (receipt.key.attemptId == k.attemptId) {
            if (!sameResult(receipt, c)) return {CommitStatus::FAILED};
            const auto& view = views[k.profileId == 101 ? 0 : 1];
            const auto status = replyReady ? CommitStatus::COMMITTED : CommitStatus::ALREADY_APPLIED;
            replyReady = false;
            return {status, view.revision, view.bestStars[static_cast<uint8_t>(k.missionId) - 1]};
        }
        if (pending.key.attemptId)
            return {sameResult(pending, c) && pending.expectedRevision == c.expectedRevision
                ? CommitStatus::PENDING : CommitStatus::FAILED};
        ProgressView view;
        if (k.robotId != current.robotId || k.attemptId != issued ||
            !read(k.profileId, k.generation, view)) return {CommitStatus::FAILED};
        if (c.expectedRevision != view.revision) return {CommitStatus::CONFLICT, view.revision};
        pending = c;
        issued = 0;
        ++writes;
        return {CommitStatus::PENDING};
    }

    // Simulate the worker completing a write, optionally losing its reply.
    void finishWrite(bool loseReply = false) {
        replyReady = !loseReply;
        assert(pending.key.attemptId);
        auto& view = views[pending.key.profileId == 101 ? 0 : 1];
        auto& best = view.bestStars[static_cast<uint8_t>(pending.key.missionId) - 1];
        if (pending.stars > best) best = pending.stars;
        ++view.revision;
        receipt = pending;
        pending = {};
    }
};

int main() {
    TwoChildren store;
    ProfilePort& profiles = store;
    ProgressPort& progress = store;
    ProgressView view;
    assert(!profiles.active().valid && !profiles.allocateAttemptId());
    store.select(101);
    const auto a = profiles.active();
    assert(!progress.read(202, a.generation, view));
    assert(!progress.read(101, a.generation + 1, view));
    assert(progress.read(101, a.generation, view));
    Candidate c{{a.robotId, a.generation, a.profileId, profiles.allocateAttemptId(), MissionId::M1_1},
                3, 1, view.revision};
    for (auto id : {MissionId::NONE, static_cast<MissionId>(23)}) {
        auto bad = c;
        bad.key.missionId = id;
        assert(progress.commit(bad).status == CommitStatus::FAILED);
    }
    assert(progress.commit(c).status == CommitStatus::PENDING);
    assert(!profiles.allocateAttemptId());
    store.beginSwitch();
    assert(!profiles.active().valid);
    assert(progress.commit(c).status == CommitStatus::PENDING && store.writes == 1);
    store.finishWrite(true);
    assert(progress.commit(c).status == CommitStatus::ALREADY_APPLIED);
    auto changed = c;
    changed.stars = 1;
    assert(progress.commit(changed).status == CommitStatus::FAILED);
    store.select(202);
    assert(progress.read(202, 7, view) && view.revision == 0 && view.bestStars[0] == 0);
    store.select(101);
    assert(progress.read(101, 7, view) && view.revision == 1 && view.bestStars[0] == 3);
    changed.key.attemptId = profiles.allocateAttemptId();
    assert(progress.commit(changed).status == CommitStatus::CONFLICT);
    changed.expectedRevision = view.revision;
    assert(progress.commit(changed).status == CommitStatus::PENDING);
    store.finishWrite();
    const auto reply = progress.commit(changed);
    assert(reply.status == CommitStatus::COMMITTED && reply.revision == 2 && reply.bestStars == 3);
    assert(progress.commit(changed).status == CommitStatus::ALREADY_APPLIED);
    assert(progress.read(101, 7, view) && view.revision == 2 && view.bestStars[0] == 3);
    assert(store.writes == 2);
}
