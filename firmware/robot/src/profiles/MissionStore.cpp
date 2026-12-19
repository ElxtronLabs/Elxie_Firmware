#include "MissionStore.h"

#include "../games/missions/Progression.h"

namespace profiles {
namespace {

constexpr uint32_t kReservationSize = 100;

bool validOutcome(const mission::Candidate& candidate) {
    // Zoom Zoom is currently the only mission with an agreed result format.
    constexpr uint8_t base = 0x01;
    constexpr uint8_t baseAndSpin = 0x03;
    return candidate.key.missionId == mission::MissionId::M1_1 &&
           ((candidate.stars == 1 && candidate.evidence == base) ||
            (candidate.stars == 3 && candidate.evidence == baseAndSpin));
}

}  // namespace

bool MissionStore::begin() {
    ready_ = banks_.load(state_) == profile_storage::LoadResult::Ready;
    if (ready_ && state_.activeId) requestReservation();
    return ready_;
}

const Child* MissionStore::activeChild() const {
    if (ready_ && state_.activeId)
        for (const auto& child : state_.children)
            if (child.id == state_.activeId) return &child;
    return nullptr;
}

void MissionStore::requestReservation() {
    if (state_.reservedThrough == UINT32_MAX) return;
    const uint32_t left = UINT32_MAX - state_.reservedThrough;
    writeState_ = state_;
    writeState_.reservedThrough += left < kReservationSize ? left : kReservationSize;
    reservationFirst_ = state_.reservedThrough + 1;
    job_ = Job::Reserve;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
}

void MissionStore::service() {
    const auto stage = mailbox_.load(std::memory_order_acquire);
    if (stage != Mailbox::Queued && stage != Mailbox::Reconciling) return;
    if (stage == Mailbox::Queued && banks_.save(writeState_)) {
        mailbox_.store(Mailbox::Saved, std::memory_order_release);
        return;
    }

    // A failed acknowledgement may follow a durable commit. Read the banks before
    // returning failure. Until the outcome is known, the activity loop sees PENDING.
    ProfileState recovered;
    if (banks_.load(recovered) != profile_storage::LoadResult::Ready) {
        mailbox_.store(Mailbox::Reconciling, std::memory_order_release);
        return;
    }
    bool applied;
    if (job_ == Job::Reserve) {
        applied = recovered.reservedThrough == writeState_.reservedThrough;
    } else {
        const auto& submitted = writeState_.missionJournal[writeState_.missionJournalSize - 1];
        applied = recovered.missionJournalSize &&
                  recovered.missionJournal[recovered.missionJournalSize - 1].attemptId ==
                      submitted.attemptId;
    }
    writeState_ = recovered;
    mailbox_.store(applied ? Mailbox::Saved : Mailbox::Unapplied, std::memory_order_release);
}

void MissionStore::collect() {
    const auto stage = mailbox_.load(std::memory_order_acquire);
    if (stage != Mailbox::Saved && stage != Mailbox::Unapplied) return;
    state_ = writeState_;
    if (stage == Mailbox::Saved && job_ == Job::Reserve) nextAttempt_ = reservationFirst_;
    if (stage == Mailbox::Saved && job_ == Job::Result)
        acknowledgedAttempt_ = state_.missionJournal[state_.missionJournalSize - 1].attemptId;
    mailbox_.store(Mailbox::Idle, std::memory_order_release);
}

mission::ProfileInfo MissionStore::active() {
    collect();
    if (!activeChild()) return {};
    return {true, state_.robotId, state_.generation, state_.activeId};
}

uint32_t MissionStore::allocateAttemptId() {
    collect();
    if (!activeChild() || mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return 0;
    if (!nextAttempt_) {
        requestReservation();
        return 0;
    }
    issuedAttempt_ = nextAttempt_;
    nextAttempt_ = nextAttempt_ == state_.reservedThrough ? 0 : nextAttempt_ + 1;
    return issuedAttempt_;
}

bool MissionStore::read(uint32_t profileId, uint32_t generation, mission::ProgressView& out) {
    collect();
    const auto* child = activeChild();
    if (!child || child->id != profileId || state_.generation != generation) return false;
    out = child->progress;
    return true;
}

mission::CommitReply MissionStore::commit(const mission::Candidate& candidate) {
    using mission::CommitStatus;
    collect();
    const auto& key = candidate.key;
    if (!ready_ || key.robotId != state_.robotId || key.generation != state_.generation ||
        !key.attemptId || !validOutcome(candidate)) return {};

    for (unsigned i = 0; i < state_.missionJournalSize; ++i) {
        const auto& entry = state_.missionJournal[i];
        if (entry.attemptId != key.attemptId) continue;
        if (entry.profileId != key.profileId || entry.missionId != key.missionId ||
            entry.stars != candidate.stars || entry.evidence != candidate.evidence) return {};
        const bool firstReply = acknowledgedAttempt_ == key.attemptId;
        if (firstReply) acknowledgedAttempt_ = 0;
        return {firstReply ? CommitStatus::COMMITTED : CommitStatus::ALREADY_APPLIED,
                entry.progressRevision, entry.bestStars};
    }

    if (mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) {
        // Pending candidate is kept separately from the worker-owned snapshot.
        if (job_ == Job::Result && pending_.key == key && pending_.stars == candidate.stars &&
            pending_.evidence == candidate.evidence &&
            pending_.expectedRevision == candidate.expectedRevision) return {CommitStatus::PENDING};
        return {};
    }

    const auto* child = activeChild();
    if (!child || child->id != key.profileId || key.attemptId != issuedAttempt_ ||
        !mission::progression::unlocked(key.missionId, child->progress.bestStars)) return {};
    if (child->progress.revision != candidate.expectedRevision)
        return {CommitStatus::CONFLICT, child->progress.revision};
    if (child->progress.revision == UINT32_MAX || state_.syncRevision == UINT64_MAX) return {};

    const auto index = static_cast<uint8_t>(key.missionId) - 1;
    writeState_ = state_;
    auto& updated = writeState_.children[child - state_.children];
    auto& best = updated.progress.bestStars[index];
    if (candidate.stars > best) best = candidate.stars;
    updated.evidence[index] |= candidate.evidence;
    ++updated.progress.revision;
    ++writeState_.syncRevision;
    auto& size = writeState_.missionJournalSize;
    auto& journal = writeState_.missionJournal;
    if (size == kMissionJournalCapacity) {
        for (unsigned i = 1; i < size; ++i) journal[i - 1] = journal[i];
        --size;
    }
    journal[size++] = {key.profileId, key.attemptId, key.missionId, candidate.stars,
                       candidate.evidence, best, updated.progress.revision, writeState_.syncRevision};
    issuedAttempt_ = 0;
    pending_ = candidate;
    job_ = Job::Result;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return {CommitStatus::PENDING};
}

}  // namespace profiles
