#pragma once

#include <atomic>

#include "../storage/ProfileBanks.h"

namespace profiles {

// Port calls run on the activity thread. A separate storage worker calls service().
class MissionStore final : public mission::ProfilePort, public mission::ProgressPort {
public:
    explicit MissionStore(profile_storage::ProfileBanks& banks) : banks_(banks) {}

    // Boot-time load. Call before either thread starts.
    bool begin();
    void service();

    mission::ProfileInfo active() override;
    uint32_t allocateAttemptId() override;
    bool read(uint32_t profileId, uint32_t generation, mission::ProgressView& out) override;
    mission::CommitReply commit(const mission::Candidate& candidate) override;

    enum class PetCheckpoint { Clean, Deferred, Pending, Failed };
    // Activity thread only. The caller supplies the score from the approved pet rules.
    bool setPetScore(const mission::ProfileInfo& owner, uint8_t score);
    bool readPetScore(const mission::ProfileInfo& owner, uint8_t& score);
    PetCheckpoint checkpointPet(uint32_t now, bool force = false);

private:
    enum class Mailbox : uint8_t { Idle, Queued, Reconciling, Saved, Unapplied };
    enum class Job : uint8_t { Reserve, Result, Pet };

    void collect();
    void requestReservation();
    const Child* activeChild() const;
    const Child* activeChild(const mission::ProfileInfo& owner) const;

    profile_storage::ProfileBanks& banks_;
    ProfileState state_{};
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
};

}  // namespace profiles
