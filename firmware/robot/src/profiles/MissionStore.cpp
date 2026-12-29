#include "MissionStore.h"

#include <string.h>

#ifdef ELXIE_SYNC_FIXTURE
#include "../fixture/FixtureData.h"
#endif

#include "../games/missions/Progression.h"

namespace profiles {
namespace {

constexpr uint32_t kReservationSize = 100;
// Provisional persistence interval, separate from pet reaction and decay rules.
constexpr uint32_t kPetCheckpointMs = 60000;

bool earnedPetAward(uint8_t before, uint8_t after) { return before < 2 && after >= 2; }
uint8_t addPetAward(uint8_t score) { return score > 95 ? 100 : score + 5; }

// The missions the robot can score (Adventures 1 to 3). Stars always follow from the objectives.
bool validOutcome(const mission::Candidate& candidate) {
    const auto adventure = mission::progression::adventureOf(candidate.key.missionId);
    return adventure >= 1 && adventure <= 3 && mission::validObjectives(candidate.evidence) &&
           candidate.stars == mission::objectiveStars(candidate.evidence);
}

}  // namespace

bool MissionStore::begin() {
    const auto state = banks_.load(state_);
    ready_ = state == profile_storage::LoadResult::Ready;
    canProvision_ = state == profile_storage::LoadResult::Empty;
    protectsPrograms_ = state == profile_storage::LoadResult::RecoveryRequired ||
                        state_.pendingLink.transactionId != 0;
    for (const auto& child : state_.children)
        protectsPrograms_ = protectsPrograms_ || child.id != 0;
#ifdef ELXIE_SYNC_FIXTURE
    ready_ = ready_ && fixture::matches(state_);
    // Upgrade only the known old synthetic seed, whose fixture stars had no objective bits.
    // This is not an inference rule for production progress or newly linked children.
    bool upgraded = false;
    if (ready_) {
        for (auto& child : state_.children) {
            if (child.evidence[0] || child.linkTransactionId) continue;
            if (child.id == fixture::kMaya && child.card == 12 &&
                (child.progress.bestStars[0] == 1 || child.progress.bestStars[0] == 2) &&
                (child.progress.revision == 1 || child.progress.revision == 2)) {
                child.evidence[0] = child.progress.bestStars[0] == 1 ? 1 : 3;
                upgraded = true;
            } else if (child.id == fixture::kArun && child.card == 13 &&
                       child.progress.bestStars[0] == 3 && child.progress.revision == 1) {
                child.evidence[0] = 7;
                upgraded = true;
            }
        }
        if (upgraded) ready_ = banks_.save(state_);
    }
#else
    if (ready_ && state_.activeId) requestReservation();
#endif
    return ready_;
}

const Child* MissionStore::activeChild() const {
    if (ready_ && state_.activeId)
        for (const auto& child : state_.children)
            if (child.id == state_.activeId) return &child;
    return nullptr;
}

const Child* MissionStore::activeChild(const mission::ProfileInfo& owner) const {
    const auto* child = activeChild();
    return child && owner.valid && owner.profileId == child->id &&
           owner.robotId == state_.robotId && owner.generation == state_.generation ? child : nullptr;
}

bool MissionStore::setPetScore(const mission::ProfileInfo& owner, uint8_t score) {
    collect();
    if (!activeChild(owner) || score > 100) return false;
    petOwner_ = owner.profileId;
    desiredPetScore_ = score;
    return true;
}

bool MissionStore::readPetScore(const mission::ProfileInfo& owner, uint8_t& score) {
    collect();
    const auto* child = activeChild(owner);
    if (!child) return false;
    score = petOwner_ == child->id ? desiredPetScore_ : child->petScore;
    return true;
}

MissionStore::PetCheckpoint MissionStore::checkpointPet(uint32_t now, bool force) {
    collect();
    if (petWriteFailed_) {
        petWriteFailed_ = false;
        return PetCheckpoint::Failed;
    }
    const auto* child = activeChild();
    if (!child || petOwner_ != child->id) return PetCheckpoint::Clean;
    const bool busy = mailbox_.load(std::memory_order_acquire) != Mailbox::Idle;
    // Even if the requested score returned to its old value, an earlier write
    // may still commit a different one. Wait before reporting a clean checkpoint.
    if (busy && job_ == Job::Pet) return PetCheckpoint::Pending;
    if (child->petScore == desiredPetScore_) return PetCheckpoint::Clean;
    if (busy || (!force && now - lastPetRequestMs_ < kPetCheckpointMs))
        return PetCheckpoint::Deferred;
    if (state_.syncRevision == UINT64_MAX) return PetCheckpoint::Failed;

    writeState_ = state_;
    writeState_.children[child - state_.children].petScore = desiredPetScore_;
    ++writeState_.syncRevision;
    lastPetRequestMs_ = now;
    job_ = Job::Pet;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return PetCheckpoint::Pending;
}

bool MissionStore::requestProgram(const mission::ProfileInfo& owner, ProgramOperation operation,
                                  uint8_t slot, const uint8_t* bytes, size_t length) {
    collect();
    if (!programs_ || !activeChild(owner) || programReplyReady_ ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    if (operation != ProgramOperation::List && slot >= kProgramSlots) return false;
    if (operation == ProgramOperation::Save && (!bytes || !length || length > sizeof program_.bytes))
        return false;
    program_.owner = owner;
    program_.operation = operation;
    program_.slot = slot;
    program_.length = operation == ProgramOperation::Save ? length : 0;
    if (program_.length) memcpy(program_.bytes, bytes, program_.length);
    job_ = Job::Program;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}

bool MissionStore::takeProgramReply(ProgramReply& reply) {
    collect();
    if (!programReplyReady_) return false;
    reply = {profile_storage::ProgramResult::Rejected, nullptr, nullptr, 0};
    if (program_.result == profile_storage::ProgramResult::RecoveryRequired)
        reply.status = program_.result;
    if (activeChild(program_.owner)) {
        reply.status = program_.result;
        if (reply.status == profile_storage::ProgramResult::Ok) {
            if (program_.operation == ProgramOperation::List) reply.slots = program_.list;
            if (program_.operation == ProgramOperation::Load) {
                reply.bytes = program_.bytes;
                reply.length = program_.length;
            }
        }
    }
    programReplyReady_ = false;
    return true;
}

void MissionStore::serviceProgram() {
    switch (program_.operation) {
    case ProgramOperation::List:
        program_.result = programs_->list(program_.owner, program_.list);
        break;
    case ProgramOperation::Load:
        program_.result = programs_->load(program_.owner, program_.slot, program_.bytes,
                                          sizeof program_.bytes, program_.length);
        break;
    case ProgramOperation::Save:
        program_.result = programs_->save(program_.owner, program_.slot, program_.bytes, program_.length);
        break;
    case ProgramOperation::Erase:
        program_.result = programs_->erase(program_.owner, program_.slot);
        break;
    }
    // Publish the same committed snapshot to mission and pet callers. Neither
    // should be able to overwrite a program update with cached metadata.
    programSnapshotReady_ = banks_.load(writeState_) == profile_storage::LoadResult::Ready;
    if (!programSnapshotReady_)
        program_.result = profile_storage::ProgramResult::RecoveryRequired;
    mailbox_.store(Mailbox::ProgramDone, std::memory_order_release);
}

bool MissionStore::requestProvision(uint32_t robotId, uint32_t generation,
                                    profile_storage::ProfileBanks::Prepare prepare, void* context) {
    collect();
    if (!canProvision_ || !robotId || !generation || linkReplyReady_ ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    writeState_ = {};
    writeState_.robotId = robotId;
    writeState_.generation = generation;
    prepareDirectory_ = prepare;
    prepareDirectoryContext_ = context;
    job_ = Job::Provision;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}

bool MissionStore::armLink(const profile_storage::LinkIdentity& link, const char* name,
                           bool slotEmpty) {
    collect();
    if (!registration_ || !ready_ || !slotEmpty || linkArmed_ || linkReplyReady_ ||
        !name || !link.profileId || !link.transactionId ||
        link.robotId != state_.robotId || link.generation != state_.generation ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    const auto length = strnlen(name, sizeof linkName_);
    if (!length || length >= sizeof linkName_) return false;
    link_ = link;
    memcpy(linkName_, name, length + 1);
    linkArmed_ = true;
    return true;
}

void MissionStore::cancelLinkCapture() {
    linkArmed_ = false;
}

bool MissionStore::consumeLinkCard(int8_t card) {
    collect();
    if (!linkArmed_) return false;
    if (card < 0 || !registration_->acceptsCard(static_cast<uint8_t>(card))) return true;
    if (mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return true;
    linkArmed_ = false;
    linkCard_ = static_cast<uint8_t>(card);
    linkConfirm_ = false;
    linkCommit_ = false;
    job_ = Job::Link;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}

bool MissionStore::confirmLink(const profile_storage::LinkIdentity& link, uint8_t card) {
    collect();
    if (!registration_ || !ready_ || linkArmed_ || linkReplyReady_ ||
        (greeting_.profileId && greeting_.profileId != link.profileId) ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    link_ = link;
    linkCard_ = card;
    linkConfirm_ = true;
    linkCommit_ = false;
    job_ = Job::Link;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}

bool MissionStore::linkReady() {
    collect();
    return registration_ && ready_;
}

bool MissionStore::commitLink(const profile_storage::LinkIdentity& link, const char* name, uint8_t card) {
    collect();
    if (!registration_ || !ready_ || linkArmed_ || linkReplyReady_ ||
        !name || !link.profileId || !link.transactionId ||
        link.robotId != state_.robotId || link.generation != state_.generation ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    const auto length = strnlen(name, sizeof linkName_);
    if (!length || length >= sizeof linkName_) return false;
    link_ = link;
    memcpy(linkName_, name, length + 1);
    linkCard_ = card;
    linkConfirm_ = false;
    linkCommit_ = true;
    job_ = Job::Link;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}

const ProfileState* MissionStore::stateView() {
    collect();
    return ready_ && mailbox_.load(std::memory_order_acquire) == Mailbox::Idle ? &state_ : nullptr;
}

bool MissionStore::takeLinkResult(profile_storage::LinkResult& result) {
    collect();
    if (!linkReplyReady_) return false;
    result = linkReply_.result;
    linkReplyReady_ = false;
    return true;
}

bool MissionStore::readPendingLink(uint32_t robotId, uint32_t generation, PendingLink& pending) {
    collect();
    pending = {};
    if (!ready_ || robotId != state_.robotId || generation != state_.generation ||
        !state_.pendingLink.transactionId) return false;
    pending = state_.pendingLink;
    return true;
}

bool MissionStore::takeGreeting(profile_storage::ProfileGreeting& greeting) {
    collect();
    if (!greeting_.profileId) return false;
    greeting = greeting_;
    greeting_ = {};
    return true;
}

void MissionStore::serviceLink() {
    if (job_ == Job::Provision) {
        const auto robotId = writeState_.robotId;
        const auto generation = writeState_.generation;
        if (!prepareDirectory_ || prepareDirectory_(prepareDirectoryContext_))
            banks_.initialize(writeState_);
        const auto result = banks_.load(writeState_);
        linkSnapshotReady_ = result == profile_storage::LoadResult::Ready;
        linkReply_ = {linkSnapshotReady_ && writeState_.robotId == robotId && writeState_.generation == generation
            ? profile_storage::LinkResult::Provisioned
            : result == profile_storage::LoadResult::Empty ? profile_storage::LinkResult::StorageError
                                                           : profile_storage::LinkResult::RecoveryRequired};
        if (linkReply_.result == profile_storage::LinkResult::RecoveryRequired)
            linkSnapshotReady_ = false;
        mailbox_.store(Mailbox::LinkDone, std::memory_order_release);
        return;
    }
    if (linkCommit_) linkReply_ = registration_->commit(link_, linkName_, linkCard_);
    else if (linkConfirm_) linkReply_ = registration_->confirm(link_, linkCard_);
    else linkReply_ = {registration_->stage(link_, linkName_, linkCard_)};
    linkSnapshotReady_ = banks_.load(writeState_) == profile_storage::LoadResult::Ready;
    if (!linkSnapshotReady_) linkReply_ = {profile_storage::LinkResult::RecoveryRequired};
    mailbox_.store(Mailbox::LinkDone, std::memory_order_release);
}

uint32_t MissionStore::linkedProfileForCard(uint8_t card) {
    collect();
    if (ready_)
        for (const auto& child : state_.children)
            if (child.id && child.card == card) return child.id;
    return 0;
}

MissionStore::Selection MissionStore::selectLinkedCard(uint8_t card) {
    collect();
    if (!ready_) return Selection::Failed;
    const auto selected = linkedProfileForCard(card);
    if (!selected) return Selection::UnknownCard;
    if (linkArmed_ || selectionReplyReady_ ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return Selection::Busy;
    if (state_.activeId == selected) return Selection::Unchanged;
    if (state_.syncRevision == UINT64_MAX) return Selection::Failed;

    writeState_ = state_;
    for (auto& child : writeState_.children)
        if (child.id && child.id == state_.activeId && petOwner_ == child.id)
            child.petScore = desiredPetScore_;
    writeState_.activeId = selected;
    ++writeState_.syncRevision;
    issuedAttempt_ = 0;
    job_ = Job::Switch;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return Selection::Pending;
}

bool MissionStore::takeSelectionResult(Selection& result) {
    collect();
    if (!selectionReplyReady_) return false;
    result = selectionResult_;
    selectionReplyReady_ = false;
    return true;
}

#ifdef ELXIE_SYNC_FIXTURE
bool MissionStore::requestFixtureAdvance() {
    collect();
    if (!ready_ || !fixture::matches(state_) || state_.syncRevision == UINT64_MAX ||
        mailbox_.load(std::memory_order_acquire) != Mailbox::Idle) return false;
    unsigned maya = kChildSlots;
    for (unsigned i = 0; i < kChildSlots; ++i)
        if (state_.children[i].id == fixture::kMaya && state_.children[i].card == 12 &&
            state_.children[i].progress.bestStars[0] == 1 && state_.children[i].progress.revision == 1)
            maya = i;
    if (maya == kChildSlots) return false;
    writeState_ = state_;
    writeState_.children[maya].progress.bestStars[0] = 2;
    writeState_.children[maya].evidence[0] = 3;
    ++writeState_.children[maya].progress.revision;
    ++writeState_.syncRevision;
    job_ = Job::FixtureAdvance;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return true;
}
#endif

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
    if (job_ == Job::Link || job_ == Job::Provision) {
        serviceLink();
        return;
    }
    if (job_ == Job::Program) {
        serviceProgram();
        return;
    }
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
#ifdef ELXIE_SYNC_FIXTURE
    } else if (job_ == Job::FixtureAdvance) {
        applied = fixture::matches(recovered) && recovered.syncRevision == writeState_.syncRevision;
#endif
    } else if (job_ == Job::CloudAck) {
        applied = recovered.cloudAckRevision == writeState_.cloudAckRevision;
    } else if (job_ == Job::Pet || job_ == Job::Switch) {
        applied = recovered.syncRevision == writeState_.syncRevision &&
                  recovered.activeId == writeState_.activeId;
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
    if (stage == Mailbox::LinkDone) {
        if (linkSnapshotReady_) {
            ready_ = true;
            canProvision_ = false;
            state_ = writeState_;
            protectsPrograms_ = protectsPrograms_ || state_.pendingLink.transactionId || state_.activeId;
            if (linkReply_.greeting.profileId) greeting_ = linkReply_.greeting;
        } else {
            ready_ = false;
            canProvision_ = job_ == Job::Provision &&
                            linkReply_.result == profile_storage::LinkResult::StorageError;
            if (!canProvision_) protectsPrograms_ = true;
        }
        linkReplyReady_ = true;
        mailbox_.store(Mailbox::Idle, std::memory_order_release);
        if (ready_ && state_.activeId && !nextAttempt_) requestReservation();
        return;
    }
    if (stage == Mailbox::ProgramDone) {
        if (!programSnapshotReady_)
            ready_ = false;
        else
            state_ = writeState_;
        programReplyReady_ = true;
        mailbox_.store(Mailbox::Idle, std::memory_order_release);
        return;
    }
    if (stage != Mailbox::Saved && stage != Mailbox::Unapplied) return;
    if (stage == Mailbox::Saved && job_ == Job::Result) {
        const auto* child = activeChild();
        if (child && petOwner_ == child->id) {
            const auto index = static_cast<uint8_t>(pending_.key.missionId) - 1;
            const auto& updated = writeState_.children[child - state_.children];
            if (earnedPetAward(child->progress.bestStars[index], updated.progress.bestStars[index]))
                desiredPetScore_ = addPetAward(desiredPetScore_);
        }
    }
    state_ = writeState_;
    if (stage == Mailbox::Saved && job_ == Job::Reserve) nextAttempt_ = reservationFirst_;
    if (stage == Mailbox::Saved && job_ == Job::Result)
        acknowledgedAttempt_ = state_.missionJournal[state_.missionJournalSize - 1].attemptId;
    if (stage == Mailbox::Unapplied && job_ == Job::Pet) petWriteFailed_ = true;
    if (job_ == Job::CloudAck) {
        cloudAckReplyReady_ = true;
        cloudAckReply_ = stage == Mailbox::Saved ? CloudAck::Confirmed : CloudAck::Failed;
    }
    if (job_ == Job::Switch) {
        selectionReplyReady_ = true;
        selectionResult_ = stage == Mailbox::Saved ? Selection::Selected : Selection::Failed;
        if (stage == Mailbox::Saved) {
            petOwner_ = 0;
            petWriteFailed_ = false;
            acknowledgedAttempt_ = 0;
            greeting_ = {};
            if (const auto* child = activeChild()) {
                greeting_.profileId = child->id;
                memcpy(greeting_.displayName, child->displayName, sizeof greeting_.displayName);
            }
        }
    }
    mailbox_.store(Mailbox::Idle, std::memory_order_release);
}

SyncRead MissionStore::syncHead(uint32_t robotId, SyncCursor& out) {
    out = {};
    collect();
    if (!ready_ || mailbox_.load(std::memory_order_acquire) == Mailbox::Reconciling)
        return SyncRead::Unavailable;
    if (!robotId || robotId != state_.robotId) return SyncRead::InvalidCursor;
    out = {state_.robotId, state_.generation, state_.syncRevision};
    return SyncRead::Ok;
}

SyncRead MissionStore::syncChanges(SyncCursor since, MissionChanges& out) {
    out = {};
    SyncCursor head;
    const auto status = syncHead(since.robotId, head);
    if (status != SyncRead::Ok) return status;
    if (since.generation != head.generation) return SyncRead::GenerationChanged;
    if (since.revision > head.revision) return SyncRead::InvalidCursor;
    uint64_t reached = since.revision;
    for (unsigned i = 0; i < state_.missionJournalSize; ++i) {
        const auto& entry = state_.missionJournal[i];
        if (entry.syncRevision <= reached) continue;
        if (entry.syncRevision - reached != 1) {
            out = {};
            return SyncRead::SnapshotRequired;
        }
        out.entries[out.count++] = entry;
        reached = entry.syncRevision;
    }
    // A pet checkpoint, profile change or program edit can advance the head
    // without a mission receipt. Never advance a delta past that missing revision.
    if (reached != head.revision) {
        out = {};
        return SyncRead::SnapshotRequired;
    }
    out.through = head;
    return SyncRead::Ok;
}

SyncRead MissionStore::syncSnapshot(uint32_t robotId, uint32_t generation, SyncSnapshot& out) {
    out = {};
    SyncCursor head;
    const auto status = syncHead(robotId, head);
    if (status != SyncRead::Ok) return status;
    if (generation != head.generation) return SyncRead::GenerationChanged;

    // Copy immediately on the activity thread. The worker can publish a newer
    // snapshot into its mailbox, but only this thread installs it in state_.
    out.cursor = head;
    out.activeProfileId = state_.activeId;
    for (const auto& child : state_.children) {
        if (!child.id) continue;
        auto& synced = out.children[out.childCount++];
        synced.profileId = child.id;
        synced.progress = child.progress;
        memcpy(synced.evidence, child.evidence, sizeof synced.evidence);
        synced.petScore = child.petScore;
        synced.rewards = child.rewards;
        for (unsigned slot = 0; slot < kProgramSlots; ++slot)
            if (child.programIds[slot]) synced.occupiedPrograms |= static_cast<uint8_t>(1u << slot);
    }
    out.recentMissionCount = state_.missionJournalSize;
    for (unsigned i = 0; i < out.recentMissionCount; ++i)
        out.recentMissions[i] = state_.missionJournal[i];
    return SyncRead::Ok;
}

MissionStore::CloudAck MissionStore::confirmCloudSync(SyncCursor cursor) {
    collect();
    if (!ready_ || cursor.robotId != state_.robotId || cursor.generation != state_.generation ||
        !cursor.revision || cursor.revision > state_.syncRevision) return CloudAck::Rejected;
    if (cloudAckReplyReady_ && requestedCloudRevision_ == cursor.revision) {
        cloudAckReplyReady_ = false;
        return cloudAckReply_;
    }
    if (cursor.revision <= state_.cloudAckRevision) return CloudAck::AlreadyConfirmed;
    if (mailbox_.load(std::memory_order_acquire) != Mailbox::Idle)
        return job_ == Job::CloudAck && requestedCloudRevision_ == cursor.revision
            ? CloudAck::Pending : CloudAck::Busy;

    cloudAckReplyReady_ = false;
    requestedCloudRevision_ = cursor.revision;
    writeState_ = state_;
    writeState_.cloudAckRevision = cursor.revision;
    job_ = Job::CloudAck;
    mailbox_.store(Mailbox::Queued, std::memory_order_release);
    return CloudAck::Pending;
}

SyncRead MissionStore::syncCloudHead(uint32_t robotId, SyncCursor& out) {
    const auto result = syncHead(robotId, out);
    if (result == SyncRead::Ok) out.revision = state_.cloudAckRevision;
    return result;
}

mission::ProfileInfo MissionStore::active() {
    collect();
    if (!activeChild()) return {};
    return {true, state_.robotId, state_.generation, state_.activeId};
}

bool MissionStore::companionSelection(uint32_t& robotId, uint32_t& generation,
                                      uint64_t& revision, uint32_t& profileId) {
    collect();
    if (!ready_ || !state_.robotId || !state_.generation) return false;
    robotId = state_.robotId;
    generation = state_.generation;
    revision = state_.syncRevision;
    profileId = activeChild() ? state_.activeId : 0;
    return true;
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
            pending_.evidence == candidate.evidence && pending_.memory == candidate.memory &&
            pending_.expectedRevision == candidate.expectedRevision) return {CommitStatus::PENDING};
        const auto* child = activeChild();
        if ((job_ == Job::Pet || job_ == Job::Program || job_ == Job::Link || job_ == Job::CloudAck) && child && child->id == key.profileId &&
            key.attemptId == issuedAttempt_) return {CommitStatus::PENDING};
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
    updated.evidence[index] |= candidate.evidence;
    // The number of objectives earned. Only an old record under review can hold more stars than that.
    const auto earned = mission::objectiveStars(updated.evidence[index]);
    if (earnedPetAward(best, earned))
        updated.petScore = addPetAward(petOwner_ == child->id ? desiredPetScore_ : child->petScore);
    if (earned > best) best = earned;
    if (!updated.progress.memory[index]) updated.progress.memory[index] = candidate.memory;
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
