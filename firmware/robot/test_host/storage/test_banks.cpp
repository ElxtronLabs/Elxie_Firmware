#include "storage/ProfileBankFiles.h"
#include "profiles/MissionStore.h"
#include "games/missions/MissionRunner.h"

#include <assert.h>
#include <string.h>
#include <vector>

using namespace profile_storage;

class FaultFiles final : public BankFiles {
public:
    std::vector<uint8_t> bytes[2];
    unsigned failWrite = 0;
    unsigned failRead = 0;
    bool tear = false;
    bool writeBeforeFailure = false;
    unsigned writes = 0;
    unsigned reads = 0;

    BankRead read(unsigned bank, uint8_t* out, size_t capacity, size_t& length) override {
        if (++reads == failRead) return BankRead::Error;
        length = bytes[bank].size();
        if (!length) return BankRead::Missing;
        if (capacity < length) return BankRead::Error;
        memcpy(out, bytes[bank].data(), length);
        return BankRead::Present;
    }

    bool write(unsigned bank, size_t offset, const uint8_t* data, size_t length) override {
        const bool fail = ++writes == failWrite;
        if (fail && !writeBeforeFailure && !tear) return false;
        if (fail && tear) length /= 2;
        if (bytes[bank].size() < offset + length) bytes[bank].resize(offset + length);
        memcpy(bytes[bank].data() + offset, data, length);
        return !fail;
    }
};

static void testMissionStore(const profiles::ProfileState& initial) {
    using mission::CommitStatus;
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore store(banks);
    assert(store.begin());
    assert(!store.allocateAttemptId());  // The control thread never reserves on flash.
    store.service();
    const auto child = store.active();
    const auto id = store.allocateAttemptId();
    assert(child.valid && id == 1);
    mission::Candidate result{{child.robotId, child.generation, child.profileId, id,
                               mission::MissionId::M1_1}, 3, 3, 1};
    assert(store.commit(result).status == CommitStatus::CONFLICT);
    result.expectedRevision = 0;
    const auto before = files.writes;
    assert(store.commit(result).status == CommitStatus::PENDING);
    assert(store.commit(result).status == CommitStatus::PENDING && files.writes == before);
    assert(!store.allocateAttemptId());
    auto changed = result;
    changed.key.profileId = 22;
    assert(store.commit(changed).status == CommitStatus::FAILED);

    // Write the commit marker successfully, but lose its acknowledgement.
    files.failWrite = before + 3;
    files.writeBeforeFailure = true;
    store.service();
    const auto saved = store.commit(result);
    assert(saved.status == CommitStatus::COMMITTED && saved.bestStars == 3 && saved.revision == 1);
    assert(store.commit(result).status == CommitStatus::ALREADY_APPLIED);

    ProfileBanks reopened(files);
    profiles::ProfileState recovered;
    assert(reopened.load(recovered) == LoadResult::Ready && recovered.missionJournalSize == 1);
    assert(recovered.children[0].progress.bestStars[0] == 3);
    assert(recovered.children[1].progress.bestStars[0] == 0);
    assert(recovered.children[0].evidence[0] == 3 && recovered.syncRevision == 1);

    profiles::MissionStore afterRestart(reopened);
    assert(afterRestart.begin());
    assert(afterRestart.commit(result).status == CommitStatus::ALREADY_APPLIED);
    afterRestart.service();
    auto replay = result;
    replay.key.attemptId = afterRestart.allocateAttemptId();
    assert(replay.key.attemptId == 101);
    replay.stars = replay.evidence = 1;
    replay.expectedRevision = 1;
    assert(afterRestart.commit(replay).status == CommitStatus::PENDING);
    files.failWrite = files.writes + 2;
    files.writeBeforeFailure = false;
    afterRestart.service();
    assert(afterRestart.commit(replay).status == CommitStatus::FAILED);

    for (unsigned i = 0; i < profiles::kMissionJournalCapacity; ++i) {
        replay.key.attemptId = afterRestart.allocateAttemptId();
        replay.expectedRevision = 1 + i;
        assert(afterRestart.commit(replay).status == CommitStatus::PENDING);
        afterRestart.service();
        const auto reply = afterRestart.commit(replay);
        assert(reply.status == CommitStatus::COMMITTED && reply.bestStars == 3);
    }
    assert(afterRestart.commit(result).status == CommitStatus::FAILED); // Expired receipt.
    assert(reopened.load(recovered) == LoadResult::Ready);
    assert(recovered.missionJournalSize == profiles::kMissionJournalCapacity);
    assert(recovered.syncRevision == 1 + profiles::kMissionJournalCapacity);
}

static void testPetCheckpoint(const profiles::ProfileState& initial) {
    using Checkpoint = profiles::MissionStore::PetCheckpoint;
    using mission::CommitStatus;
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore store(banks);
    assert(store.begin());
    store.service();

    const auto maya = store.active();
    auto arun = maya;
    arun.profileId = 22;
    auto stale = maya;
    ++stale.generation;
    uint8_t score = 0;
    assert(!store.setPetScore(arun, 45) && !store.readPetScore(arun, score));
    assert(!store.setPetScore(stale, 45) && !store.setPetScore(maya, 101));

    const auto writes = files.writes;
    assert(store.setPetScore(maya, 40) && store.setPetScore(maya, 45));
    assert(store.readPetScore(maya, score) && score == 45);
    assert(store.checkpointPet(59999) == Checkpoint::Deferred);
    store.service();
    assert(files.writes == writes);

    const auto attempt = store.allocateAttemptId();
    assert(attempt != 0);
    mission::Candidate result{{maya.robotId, maya.generation, maya.profileId, attempt,
                               mission::MissionId::M1_1}, 1, 1, 0};
    assert(store.checkpointPet(60000) == Checkpoint::Pending);
    assert(store.commit(result).status == CommitStatus::PENDING);
    // A newer score may arrive while the earlier checkpoint is being written.
    assert(store.setPetScore(maya, 60));
    store.service();
    assert(store.commit(result).status == CommitStatus::PENDING);
    assert(store.checkpointPet(60001, true) == Checkpoint::Deferred);
    store.service();
    assert(store.commit(result).status == CommitStatus::COMMITTED);
    assert(store.checkpointPet(60002) == Checkpoint::Deferred);

    assert(store.checkpointPet(60003, true) == Checkpoint::Pending);
    files.failWrite = files.writes + 2;
    store.service();
    assert(store.checkpointPet(60004, true) == Checkpoint::Failed);
    assert(store.readPetScore(maya, score) && score == 60);
    assert(store.checkpointPet(60005, true) == Checkpoint::Pending);
    store.service();
    assert(store.checkpointPet(60006, true) == Checkpoint::Clean);

    ProfileBanks reopened(files);
    profiles::ProfileState saved;
    assert(reopened.load(saved) == LoadResult::Ready);
    assert(saved.children[0].petScore == 60 && saved.children[1].petScore == 0);
    assert(saved.children[0].progress.bestStars[0] == 1 && saved.syncRevision == 3);
    assert(saved.missionJournalSize == 1 && saved.missionJournal[0].syncRevision == 2);
}

static void testZoomZoom(const profiles::ProfileState& initial) {
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore store(banks);
    assert(store.begin());
    store.service();

    mission::MissionRunner runner;
    runner.begin(&store, &store);
    mission::Ms now = 1000;
    unsigned celebrations = 0;
    mission::StepResult last;
    const auto hold = [&](unsigned duration, int16_t left, int16_t right) {
        for (unsigned tick = 0; tick < duration; tick += 20) {
            now += 20;
            last = runner.step(now, {left, right});
            for (unsigned i = 0; i < last.feedbackCount; ++i)
                if (last.feedback[i].kind == mission::FeedbackKind::CELEBRATE) ++celebrations;
        }
    };
    assert(runner.startAttempt(mission::MissionId::M1_1, now) ==
           mission::MissionRunner::BeginResult::OK);
    hold(1200, 0, 0);
    hold(400, 150, 150);
    hold(400, -150, -150);
    hold(400, -150, 150);
    hold(400, 150, -150);
    hold(400, 0, 0);
    assert(runner.phase() == mission::Phase::EVALUATING && last.stopMotion && !celebrations);
    store.service();
    hold(400, 0, 0);
    assert(runner.phase() == mission::Phase::COMPLETED && celebrations == 1);

    ProfileBanks reopened(files);
    profiles::ProfileState saved;
    assert(reopened.load(saved) == LoadResult::Ready);
    assert(saved.missionJournalSize == 1 && saved.children[0].progress.bestStars[0] == 1);
    assert(saved.children[1].progress.bestStars[0] == 0);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    profiles::ProfileDirectory directory;
    assert(directory.restore({100, 1}));
    assert(directory.link(11, 12, "Maya") && directory.link(22, 13, "Arun"));
    assert(directory.selectCard(12));
    auto old = directory.snapshot();
    testMissionStore(old);
    testPetCheckpoint(old);
    testZoomZoom(old);
    auto next = old;
    next.activeId = 22;
    next.children[0].progress.bestStars[0] = 2;
    next.children[1].progress.bestStars[1] = 3;
    next.children[1].evidence[1] = 0x12345678;
    next.children[1].petScore = 72;
    next.children[1].programIds[7] = 42;
    next.syncRevision = 2;

    FaultFiles clean;
    ProfileBanks initial(clean);
    assert(initial.initialize(old));
    assert(initial.save(old));  // exercise overwriting a previously committed inactive bank
    assert(!initial.initialize(next));

    for (unsigned stage = 1; stage <= 3; ++stage) {
        FaultFiles files = clean;
        ProfileBanks store(files);
        profiles::ProfileState out;
        assert(store.load(out) == LoadResult::Ready);
        files.failWrite = files.writes + stage;
        files.tear = stage == 2;
        assert(!store.save(next));
        assert(!store.save(next));  // reload required after an uncertain write
        ProfileBanks reopened(files);
        assert(reopened.load(out) == LoadResult::Ready && out.activeId == 11);
    }

    for (unsigned verification = 1; verification <= 2; ++verification) {
        FaultFiles files = clean;
        ProfileBanks store(files);
        profiles::ProfileState out;
        assert(store.load(out) == LoadResult::Ready);
        files.failRead = files.reads + verification;
        assert(!store.save(next));
        ProfileBanks reopened(files);
        assert(reopened.load(out) == LoadResult::Ready);
        assert(out.activeId == (verification == 1 ? 11 : 22));
    }

    FaultFiles uncertain = clean;
    ProfileBanks saving(uncertain);
    profiles::ProfileState out;
    assert(saving.load(out) == LoadResult::Ready);
    uncertain.failWrite = uncertain.writes + 3;
    uncertain.writeBeforeFailure = true;
    assert(!saving.save(next));
    ProfileBanks reopened(uncertain);
    assert(reopened.load(out) == LoadResult::Ready && out.activeId == 22);

    auto corrupt = uncertain;
    corrupt.bytes[0][10] ^= 1;
    ProfileBanks corrupted(corrupt);
    assert(corrupted.load(out) == LoadResult::RecoveryRequired);
    assert(!corrupted.initialize(old));
    auto missing = uncertain;
    missing.bytes[0].clear();
    ProfileBanks missingBank(missing);
    assert(missingBank.load(out) == LoadResult::RecoveryRequired);

    ProfileBankFiles disk(argv[1]);
    ProfileBanks store(disk);
    assert(store.load(out) == LoadResult::Empty);
    assert(store.initialize(old) && store.save(next));
    ProfileBanks afterRestart(disk);
    assert(afterRestart.load(out) == LoadResult::Ready && out.activeId == 22);
    assert(strcmp(out.children[0].displayName, "Maya") == 0);
    assert(strcmp(out.children[1].displayName, "Arun") == 0);
    assert(out.children[0].progress.bestStars[0] == 2);
    assert(out.children[1].progress.bestStars[1] == 3);
    assert(out.children[1].evidence[1] == 0x12345678);
    assert(out.children[1].petScore == 72 && out.children[1].programIds[7] == 42);
    assert(out.syncRevision == 2);

    uint32_t first;
    assert(afterRestart.reserveAttempts(100, out, first) && first == 1 && out.reservedThrough == 100);
    ProfileBanks nextBoot(disk);
    assert(nextBoot.reserveAttempts(100, out, first) && first == 101 && out.reservedThrough == 200);
    assert(!nextBoot.reserveAttempts(UINT64_MAX, out, first) && !first);
    assert(nextBoot.reserveAttempts(UINT32_MAX - 200, out, first) && first == 201);
    assert(out.reservedThrough == UINT32_MAX);
    assert(!nextBoot.reserveAttempts(1, out, first) && !first);
}
