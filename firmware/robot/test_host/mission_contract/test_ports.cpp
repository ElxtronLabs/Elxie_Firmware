#include "Ports.h"

#include <cassert>
#include <initializer_list>

using namespace missions;

// Host-only example of one outstanding write. No durable storage or game rules.
class TwoChildren final : public ProfilePort, public ProgressPort {
    ProgressView views[2]{};
    ActiveProfile current{};
    AttemptId nextId = 1;
    AttemptId issued = 0;
    Candidate pending{};
    Candidate receipt{};
    bool replyReady = false;

    static bool sameResult(const Candidate& a, const Candidate& b) {
        return a.key.robotId == b.key.robotId && a.key.generation == b.key.generation &&
               a.key.profileId == b.key.profileId && a.key.attemptId == b.key.attemptId &&
               a.key.missionId == b.key.missionId && a.stars == b.stars &&
               a.evidenceMask == b.evidenceMask;
    }

public:
    unsigned writes = 0;

    void select(ProfileId id) {
        assert(!pending.key.attemptId);
        assert(id == 101 || id == 202);
        current = {true, 42, 7, id};
        issued = 0;
    }

    void beginSwitch() {
        current.valid = false;
        issued = 0;
    }

    ActiveProfile active() const override { return current; }

    AttemptId allocateAttemptId() override {
        if (!current.valid || pending.key.attemptId) return 0;
        issued = nextId++;
        return issued;
    }

    bool read(ProfileId id, Generation generation, ProgressView& out) const override {
        if (!current.valid || id != current.profileId || generation != current.generation)
            return false;
        out = views[id == 101 ? 0 : 1];
        return true;
    }

    CommitStatus commit(const Candidate& c) override {
        const auto& k = c.key;
        if (!k.attemptId || !k.missionId || k.missionId > kMissionCount ||
            c.stars < 1 || c.stars > 3) return CommitStatus::FAILED;
        if (receipt.key.attemptId == k.attemptId) {
            if (!sameResult(receipt, c)) return CommitStatus::FAILED;
            if (!replyReady) return CommitStatus::ALREADY_APPLIED;
            replyReady = false;
            return CommitStatus::COMMITTED;
        }
        if (pending.key.attemptId)
            return sameResult(pending, c) && pending.expectedRevision == c.expectedRevision
                ? CommitStatus::PENDING : CommitStatus::FAILED;
        ProgressView view;
        if (k.robotId != current.robotId || k.attemptId != issued ||
            !read(k.profileId, k.generation, view)) return CommitStatus::FAILED;
        if (c.expectedRevision != view.revision) return CommitStatus::CONFLICT;
        pending = c;
        issued = 0;
        ++writes;
        return CommitStatus::PENDING;
    }

    // Simulate the worker completing a write, optionally losing its reply.
    void finishWrite(bool loseReply = false) {
        replyReady = !loseReply;
        assert(pending.key.attemptId);
        auto& view = views[pending.key.profileId == 101 ? 0 : 1];
        auto& best = view.bestStars[pending.key.missionId - 1];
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
    Candidate c{{a.robotId, a.generation, a.profileId, profiles.allocateAttemptId(), 1},
                3, 1, view.revision};
    for (MissionId id : {0, 23}) {
        auto bad = c;
        bad.key.missionId = id;
        assert(progress.commit(bad) == CommitStatus::FAILED);
    }
    assert(progress.commit(c) == CommitStatus::PENDING);
    assert(!profiles.allocateAttemptId());
    store.beginSwitch();
    assert(!profiles.active().valid);
    assert(progress.commit(c) == CommitStatus::PENDING && store.writes == 1);
    store.finishWrite(true);
    assert(progress.commit(c) == CommitStatus::ALREADY_APPLIED);
    auto changed = c;
    changed.stars = 1;
    assert(progress.commit(changed) == CommitStatus::FAILED);
    store.select(202);
    assert(progress.read(202, 7, view) && view.revision == 0 && view.bestStars[0] == 0);
    store.select(101);
    assert(progress.read(101, 7, view) && view.revision == 1 && view.bestStars[0] == 3);
    changed.key.attemptId = profiles.allocateAttemptId();
    assert(progress.commit(changed) == CommitStatus::CONFLICT);
    changed.expectedRevision = view.revision;
    assert(progress.commit(changed) == CommitStatus::PENDING);
    store.finishWrite();
    assert(progress.commit(changed) == CommitStatus::COMMITTED);
    assert(progress.commit(changed) == CommitStatus::ALREADY_APPLIED);
    assert(progress.read(101, 7, view) && view.revision == 2 && view.bestStars[0] == 3);
    assert(store.writes == 2);
}
