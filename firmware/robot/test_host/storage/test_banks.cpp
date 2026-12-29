#include "storage/ProfileBankFiles.h"
#include "storage/ProfilePrograms.h"
#include "storage/ProfileRegistration.h"
#include "profiles/MissionStore.h"
#include "profiles/OfflineSyncSession.h"
#include "games/missions/MissionRunner.h"
#include "games/missions/adventure2/Mission2xCardMagic.h"
#include "games/missions/Progression.h"
#include "games/missions/adventure1/Adventure1Config.h"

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
                               mission::MissionId::M1_1}, 2, 5, 1};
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
    assert(saved.status == CommitStatus::COMMITTED && saved.bestStars == 2 && saved.revision == 1);
    assert(store.commit(result).status == CommitStatus::ALREADY_APPLIED);

    ProfileBanks reopened(files);
    profiles::ProfileState recovered;
    assert(reopened.load(recovered) == LoadResult::Ready && recovered.missionJournalSize == 1);
    assert(recovered.children[0].progress.bestStars[0] == 2);
    assert(recovered.children[1].progress.bestStars[0] == 0);
    assert(recovered.children[0].evidence[0] == 5 && recovered.syncRevision == 1);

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
        assert(reply.status == CommitStatus::COMMITTED && reply.bestStars == 2);
    }
    assert(afterRestart.commit(result).status == CommitStatus::FAILED); // Expired receipt.
    assert(reopened.load(recovered) == LoadResult::Ready);
    assert(recovered.missionJournalSize == profiles::kMissionJournalCapacity);
    assert(recovered.syncRevision == 1 + profiles::kMissionJournalCapacity);
    assert(recovered.children[0].petScore == 5 && recovered.children[1].petScore == 0);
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

// Card Magic (2.1-2.6) results go through the same store as Adventure 1: one star per objective.
// Regression: validOutcome() once refused every 2.x result, so the robot said "Can't save".
static void testAdventure2Persistence(const profiles::ProfileState& initial) {
    using mission::CommitStatus;
    using mission::MissionId;
    auto state = initial;
    for (unsigned i = 0; i < 4; ++i) state.children[0].progress.bestStars[i] = 1;  // 1.1-1.4 done: 2.1 is open

    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(state));
    profiles::MissionStore store(banks);
    assert(store.begin());
    store.service();
    const auto owner = store.active();
    assert(owner.valid);

    // One attempt: commit, let the worker write it, and read the committed answer.
    const auto submit = [&](MissionId id, uint8_t stars, uint8_t evidence) {
        const uint32_t attempt = store.allocateAttemptId();
        assert(attempt);
        mission::ProgressView view;
        assert(store.read(owner.profileId, owner.generation, view));
        const mission::Candidate result{{owner.robotId, owner.generation, owner.profileId, attempt, id},
                                        stars, evidence, view.revision};
        const auto queued = store.commit(result);
        if (queued.status != CommitStatus::PENDING) return queued;
        store.service();
        return store.commit(result);
    };
    const auto best = [&](MissionId id) {
        mission::ProgressView view;
        assert(store.read(owner.profileId, owner.generation, view));
        return view.bestStars[static_cast<uint8_t>(id) - 1];
    };
    constexpr MissionId all[] = {MissionId::M2_1, MissionId::M2_2, MissionId::M2_3,
                                 MissionId::M2_4, MissionId::M2_5, MissionId::M2_6};

    // A plain win (1 star, completion only) saves for every mission, each opening the next.
    for (const MissionId id : all) {
        const auto saved = submit(id, 1, mission::Mission2xCardMagic::EVIDENCE_BASE);
        assert(saved.status == CommitStatus::COMMITTED && saved.bestStars == 1);
        assert(best(id) == 1);
    }

    // The bonus adds its own star to completion.
    const auto bonus = submit(MissionId::M2_3, 2, mission::Mission2xCardMagic::EVIDENCE_BASE |
                                                  mission::Mission2xCardMagic::EVIDENCE_BONUS);
    assert(bonus.status == CommitStatus::COMMITTED && bonus.bestStars == 2 && best(MissionId::M2_3) == 2);

    // A later, lower result never lowers the best.
    const auto lower = submit(MissionId::M2_3, 1, mission::Mission2xCardMagic::EVIDENCE_BASE);
    assert(lower.status == CommitStatus::COMMITTED && lower.bestStars == 2 && best(MissionId::M2_3) == 2);

    // Refused: stars that do not match the objectives, and anything without completion.
    assert(submit(MissionId::M2_1, 2, mission::Mission2xCardMagic::EVIDENCE_BASE).status == CommitStatus::FAILED);
    assert(submit(MissionId::M2_1, 3, mission::Mission2xCardMagic::EVIDENCE_BASE).status == CommitStatus::FAILED);
    assert(submit(MissionId::M2_1, 1, 0).status == CommitStatus::FAILED);
    assert(submit(MissionId::M2_1, 1, mission::Mission2xCardMagic::EVIDENCE_BONUS).status == CommitStatus::FAILED);
    assert(submit(MissionId::M2_1, 2, 9).status == CommitStatus::FAILED);

    // Everything survives a restart, with the evidence marks.
    ProfileBanks reopened(files);
    profiles::ProfileState loaded;
    assert(reopened.load(loaded) == LoadResult::Ready);
    for (const MissionId id : all) {
        const unsigned index = static_cast<uint8_t>(id) - 1;
        const bool bonused = id == MissionId::M2_3;
        assert(loaded.children[0].progress.bestStars[index] == (bonused ? 2 : 1));
        assert(loaded.children[0].evidence[index] == (bonused ? 5u : 1u));
        assert(loaded.children[1].progress.bestStars[index] == 0);  // the other child is untouched
    }
}

static void testAdventure1Persistence(const profiles::ProfileState& initial) {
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
    const auto step = [&](int16_t left, int16_t right, int16_t distance = -1) {
        now += 20;
        mission::Observation observed;
        observed.leftOut = left;
        observed.rightOut = right;
        observed.distanceCm = distance;
        last = runner.step(now, observed);
        for (unsigned i = 0; i < last.feedbackCount; ++i)
            if (last.feedback[i].kind == mission::FeedbackKind::CELEBRATE) ++celebrations;
    };
    const auto hold = [&](unsigned duration, int16_t left, int16_t right, int16_t distance = -1) {
        for (unsigned tick = 0; tick < duration; tick += 20) step(left, right, distance);
    };
    const auto start = [&](mission::MissionId id) {
        assert(runner.startAttempt(id, now) == mission::MissionRunner::BeginResult::OK);
        hold(1200, 0, 0);
    };
    const auto commit = [&](unsigned expectedCelebrations) {
        assert(runner.phase() == mission::Phase::EVALUATING && last.stopMotion);
        assert(celebrations == expectedCelebrations - 1);
        store.service();
        step(0, 0);
        assert(runner.phase() == mission::Phase::COMPLETED && celebrations == expectedCelebrations);
    };
    start(mission::MissionId::M1_1);
    hold(400, 150, 150);
    hold(400, -150, -150);
    hold(400, -150, 150);
    hold(400, 150, -150);
    hold(400, 0, 0);
    commit(1);

    start(mission::MissionId::M1_2);
    enum class Signal { None, Go, Stop };
    Signal signal = Signal::None;
    mission::Ms signalAt = now;
    for (unsigned elapsed = 0; elapsed < 200000 && runner.phase() == mission::Phase::RUNNING;
         elapsed += 20) {
        const auto sinceSignal = now + 20 - signalAt;
        const bool moving = (signal == Signal::Go && sinceSignal >= 400) ||
                            (signal == Signal::Stop && sinceSignal < 300);
        const int16_t output = moving ? 150 : 0;
        step(output, output);
        for (unsigned i = 0; i < last.feedbackCount; ++i) {
            switch (last.feedback[i].kind) {
                case mission::FeedbackKind::SIGNAL_GO: signal = Signal::Go; signalAt = now; break;
                case mission::FeedbackKind::SIGNAL_STOP: signal = Signal::Stop; signalAt = now; break;
                case mission::FeedbackKind::ROUND_CLEAN: signal = Signal::None; break;
                default: break;
            }
        }
    }
    commit(2);

    // Feed distances directly to exercise persistence below the controller's obstacle gate.
    start(mission::MissionId::M1_3);
    for (int tick = 0; tick < 75; ++tick)
        step(120, 120, static_cast<int16_t>(40 - 30 * tick / 75));
    hold(mission::cfg::PARK_HOLD_MS + mission::cfg::PARK_LEAVE_WAIT_MS + 1400, 0, 0, 10);  // one park, then the bonus window closes
    commit(3);

    start(mission::MissionId::M1_4);
    hold(3000, 150, 150);
    for (int remaining = 29; remaining >= 0; --remaining)
        step(static_cast<int16_t>(5 * remaining), static_cast<int16_t>(5 * remaining));
    hold(600, 0, 0);
    commit(4);

    ProfileBanks reopened(files);
    profiles::ProfileState saved;
    assert(reopened.load(saved) == LoadResult::Ready);
    const uint8_t expectedStars[] = {1, 2, 1, 2};
    assert(saved.missionJournalSize == 4);
    for (unsigned i = 0; i < 4; ++i) {
        assert(saved.children[0].progress.bestStars[i] == expectedStars[i]);
        assert(saved.children[1].progress.bestStars[i] == 0);
    }
    assert(mission::progression::unlocked(mission::MissionId::M2_1, saved.children[0].progress.bestStars));
    assert(!mission::progression::unlocked(mission::MissionId::M2_1, saved.children[1].progress.bestStars));
}

class InterruptedPrograms final : public ProgramFiles {
public:
    explicit InterruptedPrograms(FlashProgramFiles& files) : files_(files) {}
    bool tear = false;
    bool corruptReadback = false;

    bool read(const ProgramFileKey& key, uint8_t* bytes, size_t capacity, size_t& length) override {
        if (!files_.read(key, bytes, capacity, length)) return false;
        if (corruptReadback && length) bytes[0] ^= 1;
        return true;
    }

    bool write(const ProgramFileKey& key, const uint8_t* bytes, size_t length) override {
        if (tear) {
            files_.write(key, bytes, length / 2);
            return false;
        }
        return files_.write(key, bytes, length);
    }

private:
    FlashProgramFiles& files_;
};

static std::vector<uint8_t> makeProgram(const char* name) {
    std::vector<uint8_t> bytes(elx::HEADER_SIZE + elx::SCRIPT_ENTRY_SIZE + 1 + 4);
    memcpy(bytes.data(), "ELXB", 4);
    bytes[4] = elx::BYTECODE_VERSION;
    bytes[6] = 1;
    bytes[8] = 1;
    memcpy(bytes.data() + 12, name, strlen(name));
    bytes[elx::HEADER_SIZE] = elx::EV_START;
    bytes[elx::HEADER_SIZE + elx::SCRIPT_ENTRY_SIZE] = elx::OP_END;
    const uint32_t crc = elx::crc32(bytes.data(), bytes.size() - 4);
    for (unsigned i = 0; i < 4; ++i)
        bytes[bytes.size() - 4 + i] = static_cast<uint8_t>(crc >> (i * 8));
    return bytes;
}

static void testProgramSlots(const profiles::ProfileState& initial, const char* directory) {
    FaultFiles metadata;
    ProfileBanks banks(metadata);
    assert(banks.initialize(initial));
    FlashProgramFiles disk(directory);
    InterruptedPrograms files(disk);
    ProfilePrograms slots(banks, files, nullptr, nullptr);
    const mission::ProfileInfo maya{true, initial.robotId, initial.generation, 11};
    const mission::ProfileInfo arun{true, initial.robotId, initial.generation, 22};
    auto stale = maya;
    ++stale.generation;
    const auto first = makeProgram("Maya drive");
    const auto second = makeProgram("Arun spin");
    const auto replacement = makeProgram("Maya turn");

    uint8_t bytes[elx::LIMIT_MAX_PROGRAM_BYTES];
    size_t length = 0;
    ProgramInfo list[profiles::kProgramSlots];
    const auto expect = [&](const mission::ProfileInfo& owner, const std::vector<uint8_t>& expected) {
        assert(slots.load(owner, 0, bytes, sizeof bytes, length) == ProgramResult::Ok);
        assert(length == expected.size() && memcmp(bytes, expected.data(), length) == 0);
    };
    const auto select = [&](uint32_t id) {
        profiles::ProfileState state;
        assert(banks.load(state) == LoadResult::Ready);
        state.activeId = id;
        assert(banks.save(state));
    };

    assert(slots.load(maya, 0, bytes, sizeof bytes, length) == ProgramResult::Empty);
    assert(slots.save(arun, 0, second.data(), second.size()) == ProgramResult::Rejected);
    assert(slots.save(stale, 0, first.data(), first.size()) == ProgramResult::Rejected);
    assert(slots.save(maya, profiles::kProgramSlots, first.data(), first.size()) == ProgramResult::Rejected);
    assert(slots.save(maya, 0, first.data(), elx::LIMIT_MAX_PROGRAM_BYTES + 1) == ProgramResult::Rejected);
    assert(slots.save(maya, 0, first.data(), first.size() - 1) == ProgramResult::Rejected);
    assert(slots.save(maya, 0, first.data(), first.size()) == ProgramResult::Ok);
    assert(slots.list(maya, list) == ProgramResult::Ok);
    assert(list[0].size == first.size() && strcmp(list[0].name, "Maya drive") == 0);
    assert(list[1].size == 0);
    assert(slots.load(maya, 0, bytes, 1, length) == ProgramResult::Rejected && length == 0);
    select(arun.profileId);
    assert(slots.save(arun, 0, second.data(), second.size()) == ProgramResult::Ok);
    assert(slots.erase(maya, 0) == ProgramResult::Rejected);

    ProfileBanks reopened(metadata);
    ProfilePrograms afterRestart(reopened, disk, nullptr, nullptr);
    assert(afterRestart.load(arun, 0, bytes, sizeof bytes, length) == ProgramResult::Ok);
    assert(length == second.size() && memcmp(bytes, second.data(), length) == 0);

    select(maya.profileId);
    files.tear = true;
    assert(slots.save(maya, 0, replacement.data(), replacement.size()) == ProgramResult::IoError);
    files.tear = false;
    expect(maya, first);
    files.corruptReadback = true;
    assert(slots.save(maya, 0, replacement.data(), replacement.size()) == ProgramResult::IoError);
    files.corruptReadback = false;
    expect(maya, first);

    metadata.failWrite = metadata.writes + 3;
    metadata.writeBeforeFailure = true;
    assert(slots.save(maya, 0, replacement.data(), replacement.size()) == ProgramResult::Ok);
    expect(maya, replacement);
    // If the older bank cannot be invalidated, its referenced copy stays intact.
    metadata.failWrite = metadata.writes + 1;
    metadata.writeBeforeFailure = false;
    assert(slots.save(maya, 0, second.data(), second.size()) == ProgramResult::IoError);
    const ProgramFileKey olderCopy{maya.robotId, maya.generation, maya.profileId, 0, 1};
    assert(disk.read(olderCopy, bytes, sizeof bytes, length));
    assert(length == first.size() && memcmp(bytes, first.data(), length) == 0);
    expect(maya, replacement);
    assert(slots.erase(maya, 0) == ProgramResult::Ok);
    assert(slots.load(maya, 0, bytes, sizeof bytes, length) == ProgramResult::Empty);
    select(arun.profileId);
    expect(arun, second);
}

static void testProgramWorker(const profiles::ProfileState& initial, const char* directory) {
    FaultFiles metadata;
    ProfileBanks banks(metadata);
    assert(banks.initialize(initial));
    FlashProgramFiles disk(directory);
    ProfilePrograms programs(banks, disk, nullptr, nullptr);
    profiles::MissionStore worker(banks, &programs);
    using Op = profiles::MissionStore::ProgramOperation;
    assert(worker.begin() && worker.protectsPrograms());
    worker.service();
    const auto maya = worker.active();
    auto arun = maya;
    arun.profileId = 22;
    const auto image = makeProgram("Worker program");

    assert(!worker.requestProgram(arun, Op::List));
    assert(worker.requestProgram(maya, Op::Save, 1, image.data(), image.size()));
    assert(!worker.requestProgram(maya, Op::Load, 1));
    profiles::MissionStore::ProgramReply reply{};
    assert(!worker.takeProgramReply(reply));
    worker.service();
    assert(!worker.requestProgram(maya, Op::Load, 1)); // Keep the previous reply until consumed.
    assert(worker.takeProgramReply(reply) && reply.status == ProgramResult::Ok);

    assert(worker.setPetScore(maya, 40));
    assert(worker.checkpointPet(1, true) == profiles::MissionStore::PetCheckpoint::Pending);
    worker.service();
    assert(worker.checkpointPet(2, true) == profiles::MissionStore::PetCheckpoint::Clean);
    assert(worker.requestProgram(maya, Op::Load, 1));
    worker.service();
    assert(worker.takeProgramReply(reply) && reply.status == ProgramResult::Ok);
    assert(reply.length == image.size() && memcmp(reply.bytes, image.data(), reply.length) == 0);
    assert(worker.requestProgram(maya, Op::List));
    worker.service();
    assert(worker.takeProgramReply(reply) && reply.status == ProgramResult::Ok);
    assert(reply.slots[1].size == image.size() && reply.slots[0].size == 0);
    assert(worker.requestProgram(maya, Op::Erase, 1));
    worker.service();
    assert(worker.takeProgramReply(reply) && reply.status == ProgramResult::Ok);
    assert(worker.requestProgram(maya, Op::Load, 1));
    worker.service();
    assert(worker.takeProgramReply(reply) && reply.status == ProgramResult::Empty);
}

static void testRegistration() {
    FaultFiles files;
    ProfileBanks banks(files);
    constexpr uint32_t testCards = (uint32_t{1} << 3) | (uint32_t{1} << 12) | (uint32_t{1} << 13);
    ProfileRegistration registration(banks, testCards);
    const LinkIdentity maya{100, 1, 11, 0x100000001ULL};
    const LinkIdentity arun{100, 1, 22, 0x100000002ULL};
    assert(registration.stage(maya, "Maya", 12) == LinkResult::Empty);
    assert(banks.initialize({100, 1}));
    assert(registration.stage(maya, "Maya", 3) == LinkResult::Rejected); // Instruction card.
    assert(registration.stage(maya, "Maya", 14) == LinkResult::Rejected);
    assert(registration.stage(maya, "", 12) == LinkResult::Rejected);
    auto foreign = maya;
    ++foreign.generation;
    assert(registration.stage(foreign, "Maya", 12) == LinkResult::Rejected);
    assert(registration.confirm(maya, 12).result == LinkResult::Conflict);

    assert(registration.stage(maya, "Maya", 12) == LinkResult::PendingConfirmation);
    auto writes = files.writes;
    assert(registration.stage(maya, "Maya", 12) == LinkResult::PendingConfirmation);
    assert(files.writes == writes);
    assert(registration.stage(maya, "Changed", 12) == LinkResult::Conflict);
    assert(registration.stage(arun, "Arun", 13) == LinkResult::Conflict);
    ProfileBanks rebooted(files);
    ProfileRegistration resumed(rebooted, testCards);
    profiles::ProfileState state;
    profiles::PendingLink link;
    assert(resumed.pending(100, 1, link) == LinkResult::PendingConfirmation);
    assert(link.transactionId == maya.transactionId && strcmp(link.displayName, "Maya") == 0);
    assert(rebooted.load(state) == LoadResult::Ready && !state.activeId && !state.children[0].id);
    profiles::MissionStore unlinked(rebooted);
    assert(unlinked.begin() && unlinked.protectsPrograms() && !unlinked.active().valid);
    assert(resumed.confirm(maya, 13).result == LinkResult::Conflict);

    files.failWrite = files.writes + 2;
    const auto failed = resumed.confirm(maya, 12);
    assert(failed.result == LinkResult::StorageError && !failed.greeting.profileId);
    assert(resumed.pending(100, 1, link) == LinkResult::PendingConfirmation);
    files.failWrite = files.writes + 3;
    files.writeBeforeFailure = true;
    const auto confirmed = resumed.confirm(maya, 12);
    assert(confirmed.result == LinkResult::Registered && confirmed.greeting.profileId == 11);
    assert(strcmp(confirmed.greeting.displayName, "Maya") == 0);
    writes = files.writes;
    const auto duplicate = resumed.confirm(maya, 12);
    assert(duplicate.result == LinkResult::AlreadyRegistered && !duplicate.greeting.profileId);
    assert(files.writes == writes);

    assert(resumed.stage(arun, "Arun", 12) == LinkResult::Rejected);
    assert(resumed.stage(arun, "Arun", 13) == LinkResult::PendingConfirmation);
    const auto second = resumed.confirm(arun, 13);
    assert(second.result == LinkResult::Registered && second.greeting.profileId == 22);
    assert(strcmp(second.greeting.displayName, "Arun") == 0);
    assert(rebooted.load(state) == LoadResult::Ready);
    assert(state.activeId == 11 && state.children[1].id == 22 && state.syncRevision == 2);
    assert(!state.pendingLink.transactionId);
    const LinkIdentity third{100, 1, 33, 99};
    assert(resumed.stage(third, "Third", 0) == LinkResult::Rejected);
    // Even an available card pattern cannot add a third child.
    ProfileRegistration extended(rebooted, testCards | 1);
    assert(extended.stage(third, "Third", 0) == LinkResult::Rejected);
}

static void testRegistrationWorker() {
    FaultFiles files;
    ProfileBanks banks(files);
    ProfileRegistration registration(banks, uint32_t{1} << 12);
    profiles::MissionStore store(banks, nullptr, &registration);
    const LinkIdentity maya{100, 1, 11, 500};
    assert(!store.begin() && store.canProvision());
    assert(store.requestProvision(100, 1));
    store.service();
    LinkResult reply;
    assert(store.takeLinkResult(reply) && reply == LinkResult::Provisioned);
    assert(!store.canProvision() && !store.active().valid);
    assert(!store.armLink(maya, "Maya", false));
    assert(!store.consumeLinkCard(12));
    assert(store.armLink(maya, "Maya", true));
    store.cancelLinkCapture();
    assert(!store.consumeLinkCard(12));
    assert(store.armLink(maya, "Maya", true));
    assert(store.consumeLinkCard(3)); // An instruction card is ignored during capture.
    assert(!store.takeLinkResult(reply));
    assert(store.consumeLinkCard(12));
    assert(!store.consumeLinkCard(12));
    assert(!store.active().valid);
    store.service();
    assert(store.takeLinkResult(reply) && reply == LinkResult::PendingConfirmation);
    assert(store.protectsPrograms());
    profiles::PendingLink pending;
    assert(!store.readPendingLink(100, 2, pending));
    assert(store.readPendingLink(100, 1, pending) && pending.card == 12);
    ProfileGreeting greeting;
    assert(!store.takeGreeting(greeting));
    assert(store.confirmLink(maya, 12));
    store.service();
    assert(store.takeLinkResult(reply) && reply == LinkResult::Registered);
    assert(store.active().profileId == 11);
    assert(store.takeGreeting(greeting) && strcmp(greeting.displayName, "Maya") == 0);
    assert(!store.takeGreeting(greeting));
    store.service(); // First child gets an attempt range.
    assert(store.confirmLink(maya, 12));
    store.service();
    assert(store.takeLinkResult(reply) && reply == LinkResult::AlreadyRegistered);
    assert(!store.takeGreeting(greeting));
}

static void testRegistrationCommit() {
    FaultFiles files;
    ProfileBanks banks(files);
    constexpr uint32_t cards = (uint32_t{1} << 3) | (uint32_t{1} << 12) | (uint32_t{1} << 13) | (uint32_t{1} << 14);
    ProfileRegistration registration(banks, cards);
    const LinkIdentity maya{100, 1, 11, 0x200000001ULL};
    const LinkIdentity arun{100, 1, 22, 0x200000002ULL};
    const LinkIdentity third{100, 1, 33, 0x200000003ULL};
    assert(registration.commit(maya, "Maya", 12).result == LinkResult::Empty);
    assert(banks.initialize({100, 1}));
    assert(registration.commit(maya, "Maya", 3).result == LinkResult::Rejected);   // not a profile card
    assert(registration.commit(maya, "", 12).result == LinkResult::Rejected);
    assert(registration.commit({100, 2, 11, 1}, "Maya", 12).result == LinkResult::Rejected); // other generation
    profiles::ProfileState state;
    assert(banks.load(state) == LoadResult::Ready && !state.children[0].id && state.syncRevision == 0);

    const auto first = registration.commit(maya, "Maya", 12);
    assert(first.result == LinkResult::Registered && first.greeting.profileId == 11);
    assert(banks.load(state) == LoadResult::Ready);
    assert(state.children[0].id == 11 && state.children[0].card == 12 && state.activeId == 11);
    assert(state.children[0].linkTransactionId == maya.transactionId && !state.pendingLink.transactionId);
    assert(strcmp(state.children[0].displayName, "Maya") == 0 && state.syncRevision == 1);

    // Retry of the committed link writes nothing; any other reuse is a conflict.
    unsigned writes = files.writes;
    assert(registration.commit(maya, "Maya", 12).result == LinkResult::AlreadyRegistered);
    assert(files.writes == writes);
    assert(registration.commit(maya, "Mayo", 12).result == LinkResult::Conflict);
    assert(registration.commit({100, 1, 99, maya.transactionId}, "Maya", 12).result == LinkResult::Conflict);
    assert(registration.commit(maya, "Maya", 13).result == LinkResult::Conflict);
    assert(files.writes == writes);

    // Card or profile already in use, and a stale pending record that must not block.
    assert(registration.commit(arun, "Arun", 12).result == LinkResult::Rejected);
    assert(registration.commit({100, 1, 11, 0x200000009ULL}, "Arun", 13).result == LinkResult::Rejected);
    assert(registration.stage({100, 1, 44, 0x2000000AAULL}, "Old", 14) == LinkResult::PendingConfirmation);

    // A write that fails before reaching storage leaves the second child unlinked.
    files.failWrite = files.writes + 1;
    files.writeBeforeFailure = false;
    assert(registration.commit(arun, "Arun", 13).result == LinkResult::StorageError);
    assert(banks.load(state) == LoadResult::Ready && !state.children[1].id);
    assert(state.pendingLink.transactionId == 0x2000000AAULL);   // untouched: the old record remains
    files.failWrite = 0;

    // A write that lands but reports failure is reconciled by reading the banks back.
    files.failWrite = files.writes + 3;
    files.writeBeforeFailure = true;
    const auto landed = registration.commit(arun, "Arun", 13);
    assert(landed.result == LinkResult::Registered);
    files.failWrite = 0;
    assert(banks.load(state) == LoadResult::Ready);
    assert(state.children[1].id == 22 && state.children[1].card == 13 && state.activeId == 11);
    assert(!state.pendingLink.transactionId && state.syncRevision == 2);

    // Two children: a third is refused even with a free card pattern.
    assert(registration.commit(third, "Third", 14).result == LinkResult::Rejected);
}

static void testCommitLinkWorker() {
    FaultFiles files;
    ProfileBanks banks(files);
    ProfileRegistration registration(banks, (uint32_t{1} << 12) | (uint32_t{1} << 13));
    profiles::MissionStore store(banks, nullptr, &registration);
    const LinkIdentity maya{100, 1, 11, 700};
    assert(!store.begin() && store.canProvision() && !store.linkReady());
    assert(!store.commitLink(maya, "Maya", 12) && !store.stateView());
    assert(store.requestProvision(100, 1));
    store.service();
    LinkResult reply;
    assert(store.takeLinkResult(reply) && reply == LinkResult::Provisioned);
    assert(store.linkReady() && store.stateView() && !store.stateView()->children[0].id);
    assert(!store.commitLink({100, 2, 11, 700}, "Maya", 12));
    assert(!store.commitLink(maya, "", 12));
    assert(store.commitLink(maya, "Maya", 12));
    assert(!store.stateView());                    // busy while the worker owns the snapshot
    assert(!store.commitLink(maya, "Maya", 12));
    assert(!store.takeLinkResult(reply));          // nothing before the worker has run
    store.service();
    assert(store.takeLinkResult(reply) && reply == LinkResult::Registered);
    assert(!store.stateView());                    // the first child's attempt range is being reserved
    store.service();
    assert(store.stateView() && store.stateView()->children[0].id == 11 && store.active().profileId == 11);
    profile_storage::ProfileGreeting greeting;
    assert(store.takeGreeting(greeting) && strcmp(greeting.displayName, "Maya") == 0);
    assert(store.commitLink(maya, "Maya", 12));
    store.service();
    assert(store.takeLinkResult(reply) && reply == LinkResult::AlreadyRegistered);
    assert(!store.takeGreeting(greeting));
}

static void testProfileSelection(const profiles::ProfileState& initial) {
    using Selection = profiles::MissionStore::Selection;
    using mission::CommitStatus;
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore store(banks);
    assert(store.begin());
    store.service();

    const auto maya = store.active();
    assert(store.selectLinkedCard(12) == Selection::Unchanged);
    assert(store.selectLinkedCard(31) == Selection::UnknownCard);
    assert(store.setPetScore(maya, 17));
    const auto attempt = store.allocateAttemptId();
    assert(attempt != 0);
    const mission::Candidate result{{maya.robotId, maya.generation, maya.profileId, attempt,
                                    mission::MissionId::M1_1}, 1, 1, 0};
    assert(store.commit(result).status == CommitStatus::PENDING);
    assert(store.selectLinkedCard(13) == Selection::Busy);
    store.service();
    assert(store.commit(result).status == CommitStatus::COMMITTED);

    assert(store.selectLinkedCard(13) == Selection::Pending);
    assert(store.active().profileId == maya.profileId && !store.allocateAttemptId());
    ProfileGreeting greeting;
    assert(!store.takeGreeting(greeting));
    files.failWrite = files.writes + 2;
    store.service();
    Selection reply;
    assert(store.takeSelectionResult(reply) && reply == Selection::Failed);
    assert(store.active().profileId == maya.profileId && !store.takeGreeting(greeting));
    uint8_t score = 0;
    assert(store.readPetScore(maya, score) && score == 17);

    assert(store.selectLinkedCard(13) == Selection::Pending);
    files.failWrite = files.writes + 3;
    files.writeBeforeFailure = true;
    store.service();
    assert(store.takeSelectionResult(reply) && reply == Selection::Selected);
    assert(store.active().profileId == 22);
    assert(store.takeGreeting(greeting) && greeting.profileId == 22);
    assert(strcmp(greeting.displayName, "Arun") == 0 && !store.takeGreeting(greeting));

    ProfileBanks rebooted(files);
    profiles::ProfileState state;
    assert(rebooted.load(state) == LoadResult::Ready);
    assert(state.activeId == 22 && state.children[0].petScore == 17 && state.children[1].petScore == 0);
    assert(state.children[0].progress.bestStars[0] == 1 && state.children[1].progress.bestStars[0] == 0);
    profiles::MissionStore restored(rebooted);
    assert(restored.begin() && restored.active().profileId == 22 && !restored.takeGreeting(greeting));
}

static void testOfflineSync(const profiles::ProfileState& initial) {
    using profiles::SyncRead;
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore store(banks);
    assert(store.begin());
    store.service();
    const auto owner = store.active();

    profiles::SyncCursor head;
    assert(store.syncHead(owner.robotId + 1, head) == SyncRead::InvalidCursor && !head.robotId);
    assert(store.syncHead(owner.robotId, head) == SyncRead::Ok && head.revision == 0);
    const auto start = head;
    profiles::MissionChanges changes;
    profiles::SyncSnapshot snapshot;
    assert(store.syncChanges(start, changes) == SyncRead::Ok && !changes.count);
    auto stale = start;
    ++stale.generation;
    assert(store.syncChanges(stale, changes) == SyncRead::GenerationChanged && !changes.count);
    assert(store.syncSnapshot(stale.robotId, stale.generation, snapshot) == SyncRead::GenerationChanged);
    assert(!snapshot.childCount && !snapshot.cursor.robotId);
    const profiles::SyncCursor future{owner.robotId, owner.generation, 1};
    assert(store.syncChanges(future, changes) == SyncRead::InvalidCursor);

    const auto submit = [&](uint32_t revision, uint8_t stars, uint8_t evidence) {
        const uint32_t attempt = store.allocateAttemptId();
        assert(attempt);
        const mission::Candidate result{{owner.robotId, owner.generation, owner.profileId, attempt,
                                        mission::MissionId::M1_1}, stars, evidence, revision};
        assert(store.commit(result).status == mission::CommitStatus::PENDING);
        return result;
    };
    const auto first = submit(0, 2, 5);
    assert(store.syncChanges(start, changes) == SyncRead::Ok && !changes.count);
    store.service();
    assert(store.syncChanges(start, changes) == SyncRead::Ok && changes.count == 1);
    assert(changes.entries[0].attemptId == first.key.attemptId && changes.entries[0].bestStars == 2);
    assert(changes.through.revision == 1);
    assert(store.syncChanges(start, changes) == SyncRead::Ok && changes.count == 1);
    assert(changes.entries[0].attemptId == first.key.attemptId); // Lost response can be replayed.
    assert(store.syncSnapshot(owner.robotId, owner.generation, snapshot) == SyncRead::Ok);
    assert(snapshot.cursor.revision == 1 && snapshot.childCount == 2);
    assert(snapshot.children[0].profileId == 11 && snapshot.children[0].progress.bestStars[0] == 2);
    assert(snapshot.children[1].profileId == 22 && snapshot.children[1].progress.bestStars[0] == 0);

    assert(store.setPetScore(owner, 31));
    assert(store.checkpointPet(100, true) == profiles::MissionStore::PetCheckpoint::Pending);
    store.service();
    assert(store.syncChanges(start, changes) == SyncRead::SnapshotRequired);
    assert(!changes.count && !changes.through.robotId); // Never return a partial batch over a gap.
    assert(snapshot.cursor.revision == 1 && snapshot.children[0].petScore == 5);
    assert(store.syncSnapshot(owner.robotId, owner.generation, snapshot) == SyncRead::Ok);
    assert(snapshot.cursor.revision == 2 && snapshot.children[0].petScore == 31);

    const auto checkpoint = snapshot.cursor;
    for (unsigned i = 0; i < profiles::kMissionJournalCapacity; ++i) {
        submit(1 + i, 1, 1);
        store.service();
    }
    assert(store.syncChanges(checkpoint, changes) == SyncRead::Ok);
    assert(changes.count == profiles::kMissionJournalCapacity && changes.entries[0].syncRevision == 3);
    assert(changes.entries[changes.count - 1].bestStars == 2);
    const auto caughtUp = changes.through;
    submit(1 + profiles::kMissionJournalCapacity, 1, 1);
    store.service();
    assert(store.syncChanges(checkpoint, changes) == SyncRead::SnapshotRequired);
    assert(store.syncChanges(caughtUp, changes) == SyncRead::Ok && changes.count == 1);
    const auto latest = changes.through;
    assert(store.syncChanges(changes.through, changes) == SyncRead::Ok && !changes.count);
    assert(changes.through.revision == latest.revision);

    ProfileBanks reopened(files);
    profiles::MissionStore afterRestart(reopened);
    assert(afterRestart.begin());
    assert(afterRestart.syncChanges(caughtUp, changes) == SyncRead::Ok && changes.count == 1);
    assert(changes.through.revision == latest.revision);
    assert(afterRestart.syncSnapshot(owner.robotId, owner.generation, snapshot) == SyncRead::Ok);
    assert(snapshot.recentMissionCount == profiles::kMissionJournalCapacity);
    assert(snapshot.children[0].progress.bestStars[0] == 2 && snapshot.children[0].petScore == 31);

    // A separate store represents the authority after a reset, not a reset implementation.
    FaultFiles resetFiles;
    ProfileBanks resetBanks(resetFiles);
    assert(resetBanks.initialize({owner.robotId, owner.generation + 1}));
    profiles::MissionStore resetStore(resetBanks);
    assert(resetStore.begin());
    assert(resetStore.syncChanges(latest, changes) == SyncRead::GenerationChanged);
    assert(resetStore.syncSnapshot(owner.robotId, owner.generation + 1, snapshot) == SyncRead::Ok);
    assert(snapshot.childCount == 0 && snapshot.recentMissionCount == 0 && !snapshot.activeProfileId);
}

static void testSyncTransfer(const profiles::ProfileState& initial) {
    using profiles::SyncRead;
    using Ack = profiles::MissionStore::CloudAck;
    using PageKind = profiles::SyncPage::Kind;
    FaultFiles files;
    ProfileBanks banks(files);
    assert(banks.initialize(initial));
    profiles::MissionStore worker(banks);
    assert(worker.begin());
    worker.service();

    const auto child = worker.active();
    const mission::Candidate outcome{{child.robotId, child.generation, child.profileId,
                                      worker.allocateAttemptId(), mission::MissionId::M1_1}, 1, 1, 0};
    assert(worker.commit(outcome).status == mission::CommitStatus::PENDING);
    worker.service();

    profiles::OfflineSyncSession session(worker);
    profiles::SyncTransfer transfer;
    profiles::SyncPage page;
    profiles::SyncCursor receipt, cloud;
    assert(session.open(0, child.robotId) == SyncRead::InvalidCursor);
    assert(session.open(55, child.robotId) == SyncRead::Ok);
    assert(session.start(54, nullptr, transfer) == SyncRead::InvalidCursor);
    assert(session.start(55, nullptr, transfer) == SyncRead::Ok);
    assert(transfer.snapshot && transfer.cursor.revision == 1 && transfer.pageCount == 3);
    const auto firstTransfer = transfer.id;
    assert(!session.acknowledgeLocal(55, firstTransfer, receipt));
    assert(session.page(55, firstTransfer, 1, page) == SyncRead::InvalidCursor);
    assert(session.page(55, firstTransfer, 0, page) == SyncRead::Ok);
    assert(page.kind == PageKind::Child && page.child.profileId == 11);
    assert(session.page(55, firstTransfer, 0, page) == SyncRead::Ok); // lost page response

    assert(worker.setPetScore(child, 45));
    assert(worker.checkpointPet(100, true) == profiles::MissionStore::PetCheckpoint::Pending);
    worker.service();
    assert(worker.checkpointPet(101, true) == profiles::MissionStore::PetCheckpoint::Clean);

    assert(session.page(55, firstTransfer, 1, page) == SyncRead::Ok);
    assert(page.kind == PageKind::Child && page.child.profileId == 22);
    assert(session.page(55, firstTransfer, 2, page) == SyncRead::Ok);
    assert(page.kind == PageKind::Mission && page.mission.attemptId == outcome.key.attemptId);
    const auto beforeAck = files.writes;
    assert(session.acknowledgeLocal(55, firstTransfer, receipt) && receipt.revision == 1);
    assert(worker.syncCloudHead(child.robotId, cloud) == SyncRead::Ok && cloud.revision == 0);
    assert(files.writes == beforeAck);

    assert(session.start(55, &receipt, transfer) == SyncRead::Ok && transfer.snapshot);
    assert(transfer.cursor.revision == 2);
    assert(session.page(55, firstTransfer, 0, page) == SyncRead::InvalidCursor);
    assert(session.page(55, transfer.id, 0, page) == SyncRead::Ok && page.child.petScore == 45);
    session.close();
    assert(session.page(55, transfer.id, 1, page) == SyncRead::InvalidCursor);

    auto stale = receipt;
    ++stale.generation;
    assert(worker.confirmCloudSync(stale) == Ack::Rejected);
    const profiles::SyncCursor future{child.robotId, child.generation, 3};
    assert(worker.confirmCloudSync(future) == Ack::Rejected);
    assert(worker.confirmCloudSync(receipt) == Ack::Pending);
    assert(worker.confirmCloudSync(receipt) == Ack::Pending && files.writes == beforeAck);
    files.failWrite = files.writes + 2;
    worker.service();
    assert(worker.confirmCloudSync(receipt) == Ack::Failed);
    assert(worker.syncCloudHead(child.robotId, cloud) == SyncRead::Ok && cloud.revision == 0);
    assert(worker.confirmCloudSync(receipt) == Ack::Pending);
    files.failWrite = files.writes + 3;
    files.writeBeforeFailure = true;
    worker.service();
    assert(worker.confirmCloudSync(receipt) == Ack::Confirmed);
    assert(worker.confirmCloudSync(receipt) == Ack::AlreadyConfirmed);

    ProfileBanks rebooted(files);
    profiles::MissionStore restored(rebooted);
    assert(restored.begin());
    assert(restored.syncCloudHead(child.robotId, cloud) == SyncRead::Ok && cloud.revision == 1);
    profiles::SyncSnapshot snapshot;
    assert(restored.syncSnapshot(child.robotId, child.generation, snapshot) == SyncRead::Ok);
    assert(snapshot.cursor.revision == 2 && snapshot.recentMissionCount == 1);
    assert(snapshot.children[0].progress.bestStars[0] == 1 && snapshot.children[0].petScore == 45);
    ProfileBanks rollbackCheck(files);
    profiles::ProfileState staleBank;
    assert(rollbackCheck.load(staleBank) == LoadResult::Ready);
    staleBank.cloudAckRevision = 0;
    assert(!rollbackCheck.save(staleBank));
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
    testAdventure1Persistence(old);
    testAdventure2Persistence(old);
    testProgramSlots(old, argv[1]);
    testProgramWorker(old, argv[1]);
    testRegistration();
    testRegistrationWorker();
    testRegistrationCommit();
    testCommitLinkWorker();
    testProfileSelection(old);
    testOfflineSync(old);
    testSyncTransfer(old);
    auto next = old;
    next.activeId = 22;
    next.children[0].progress.bestStars[0] = 2;
    next.children[1].progress.bestStars[1] = 3;
    next.children[1].evidence[1] = 0x12345678;
    next.children[1].petScore = 72;
    next.children[1].progress.memory[9] = 0xa5c3;
    next.children[1].reviewMissions = 1u << 21;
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
    assert(out.children[1].progress.memory[9] == 0xa5c3 && out.children[1].reviewMissions == 1u << 21);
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
