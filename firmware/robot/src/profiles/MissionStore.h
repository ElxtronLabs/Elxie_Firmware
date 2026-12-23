#pragma once

#include <atomic>

#include "../storage/ProfilePrograms.h"
#include "../storage/ProfileRegistration.h"
#include "ProfileSync.h"

namespace profiles {

// Port calls run on the activity thread. A separate storage worker calls service().
class MissionStore final : public mission::ProfilePort, public mission::ProgressPort {
public:
    explicit MissionStore(profile_storage::ProfileBanks& banks,
                          profile_storage::ProfilePrograms* programs = nullptr,
                          profile_storage::ProfileRegistration* registration = nullptr)
        : banks_(banks), programs_(programs), registration_(registration) {}

    // Boot-time load. Call before either thread starts.
    bool begin();
    void service();
#ifdef ELXIE_SYNC_FIXTURE
    bool requestFixtureAdvance();
#endif
    bool canProvision() const { return canProvision_; }
    // Boot diagnostics, before the worker starts. Afterwards use stateView().
    const ProfileState* committedState() const { return ready_ ? &state_ : nullptr; }
    // Trusted claim/factory adapter only. The worker verifies both metadata banks are absent.
    bool requestProvision(uint32_t robotId, uint32_t generation,
                          profile_storage::ProfileBanks::Prepare prepare = nullptr,
                          void* context = nullptr);
    bool protectsPrograms() const { return protectsPrograms_; }

    enum class ProgramOperation : uint8_t { List, Load, Save, Erase };
    // Callers own activity/session authorization. Requests are bound to the current child.
    bool requestProgram(const mission::ProfileInfo& owner, ProgramOperation operation,
                        uint8_t slot = 0, const uint8_t* bytes = nullptr, size_t length = 0);
    // Returned buffers remain valid until the next program request.
    struct ProgramReply {
        profile_storage::ProgramResult status;
        const profile_storage::ProgramInfo* slots;
        const uint8_t* bytes;
        size_t length;
    };
    bool takeProgramReply(ProgramReply& reply);

    // Trusted activity/app adapter only. Arm after verifying the parent and an empty reader.
    bool armLink(const profile_storage::LinkIdentity& link, const char* name, bool slotEmpty);
    void cancelLinkCapture();
    bool consumeLinkCard(int8_t card);
    bool confirmLink(const profile_storage::LinkIdentity& link, uint8_t card);
    // Companion flow: one durable save links the child (profile, name and card together), or
    // nothing changes. The caller has verified the card in the slot. False when the store is busy.
    bool commitLink(const profile_storage::LinkIdentity& link, const char* name, uint8_t card);
    bool takeLinkResult(profile_storage::LinkResult& result);
    // Committed state for read-only validation. Null until storage is ready. Valid on the
    // activity thread until the next MissionStore call. Also null while a link job is in flight.
    const ProfileState* stateView();
    bool linkReady();  // storage loaded and link registration available
    bool readPendingLink(uint32_t robotId, uint32_t generation, PendingLink& pending);
    bool takeGreeting(profile_storage::ProfileGreeting& greeting);

    enum class Selection { UnknownCard, Unchanged, Busy, Pending, Selected, Failed };
    // Only after the controller stops motion and settles the previous activity.
    uint32_t linkedProfileForCard(uint8_t card);
    Selection selectLinkedCard(uint8_t card);
    bool takeSelectionResult(Selection& result);

    // Internal read-only sync API. Only the verified parent/session adapter may call
    // these device-wide methods. The robot ID here scopes a request, not authorization.
    SyncRead syncHead(uint32_t robotId, SyncCursor& out);
    SyncRead syncChanges(SyncCursor since, MissionChanges& out);
    SyncRead syncSnapshot(uint32_t robotId, uint32_t generation, SyncSnapshot& out);

    enum class CloudAck { Confirmed, AlreadyConfirmed, Pending, Busy, Rejected, Failed };
    // Trusted app/backend adapter only, once backend persistence is verified.
    CloudAck confirmCloudSync(SyncCursor cursor);
    SyncRead syncCloudHead(uint32_t robotId, SyncCursor& out);

    mission::ProfileInfo active() override;
    // Committed selection for the companion app. selectionRevision only ever increases within a
    // generation. Returns false until a valid profile state is loaded. profileId 0 = none selected.
    bool companionSelection(uint32_t& robotId, uint32_t& generation, uint64_t& revision, uint32_t& profileId);
    uint32_t allocateAttemptId() override;
    bool read(uint32_t profileId, uint32_t generation, mission::ProgressView& out) override;
    mission::CommitReply commit(const mission::Candidate& candidate) override;

    enum class PetCheckpoint { Clean, Deferred, Pending, Failed };
    // Activity thread only. The caller supplies the score from the approved pet rules.
    bool setPetScore(const mission::ProfileInfo& owner, uint8_t score);
    bool readPetScore(const mission::ProfileInfo& owner, uint8_t& score);
    PetCheckpoint checkpointPet(uint32_t now, bool force = false);

private:
    enum class Mailbox : uint8_t { Idle, Queued, Reconciling, Saved, Unapplied, ProgramDone, LinkDone };
    enum class Job : uint8_t { Reserve, Result, Pet, Program, Link, Provision, Switch, CloudAck
#ifdef ELXIE_SYNC_FIXTURE
        , FixtureAdvance
#endif
    };

    void collect();
    void serviceProgram();
    void serviceLink();
    void requestReservation();
    const Child* activeChild() const;
    const Child* activeChild(const mission::ProfileInfo& owner) const;

    profile_storage::ProfileBanks& banks_;
    profile_storage::ProfilePrograms* programs_;
    profile_storage::ProfileRegistration* registration_;
    ProfileState state_{};
    bool protectsPrograms_ = false;
    bool canProvision_ = false;
    profile_storage::ProfileBanks::Prepare prepareDirectory_ = nullptr;
    void* prepareDirectoryContext_ = nullptr;
    bool ready_ = false;
    uint32_t nextAttempt_ = 0;
    uint32_t issuedAttempt_ = 0;
    uint32_t acknowledgedAttempt_ = 0;
    mission::Candidate pending_{};
    uint32_t petOwner_ = 0;
    uint8_t desiredPetScore_ = 0;
    uint32_t lastPetRequestMs_ = 0;
    bool petWriteFailed_ = false;

    // The release/acquire mailbox transfers this snapshot between the two threads.
    std::atomic<Mailbox> mailbox_{Mailbox::Idle};
    Job job_ = Job::Reserve;
    ProfileState writeState_{};
    uint32_t reservationFirst_ = 0;

    struct ProgramRequest {
        mission::ProfileInfo owner{};
        ProgramOperation operation = ProgramOperation::List;
        uint8_t slot = 0;
        size_t length = 0;
        uint8_t bytes[elx::LIMIT_MAX_PROGRAM_BYTES]{};
        profile_storage::ProgramInfo list[kProgramSlots]{};
        profile_storage::ProgramResult result = profile_storage::ProgramResult::Rejected;
    } program_;
    bool programSnapshotReady_ = false;
    bool programReplyReady_ = false;

    profile_storage::LinkIdentity link_{};
    char linkName_[kNameBytes + 1]{};
    uint8_t linkCard_ = 0;
    bool linkArmed_ = false;
    bool linkConfirm_ = false;
    bool linkCommit_ = false;
    bool linkSnapshotReady_ = false;
    bool linkReplyReady_ = false;
    profile_storage::LinkReply linkReply_{profile_storage::LinkResult::Empty};
    profile_storage::ProfileGreeting greeting_{};
    Selection selectionResult_ = Selection::Pending;
    bool selectionReplyReady_ = false;
    uint64_t requestedCloudRevision_ = 0;
    bool cloudAckReplyReady_ = false;
    CloudAck cloudAckReply_ = CloudAck::Pending;
};

}  // namespace profiles
