#pragma once

#include "../games/missions/Ports.h"

namespace profiles {

inline constexpr unsigned kChildSlots = 2;
inline constexpr unsigned kProgramSlots = 8;
inline constexpr unsigned kNameBytes = 64;
inline constexpr unsigned kCardPatterns = 32;

struct Child {
    uint32_t id = 0;
    uint8_t card = 0;
    char displayName[kNameBytes + 1]{};
    mission::ProgressView progress{};
    uint32_t evidence[mission::MISSION_COUNT]{};
    uint8_t petScore = 0;
    uint32_t rewards = 0;
    // Physical copy reference for each slot: 0 = empty, 1 or 2 = committed copy.
    uint64_t programIds[kProgramSlots]{};
    uint64_t linkTransactionId = 0;
    // Missions (bit = mission id - 1) whose saved objectives could not be fully established when the
    // scoring rules changed. Kept for diagnosis: their stars are never lowered.
    uint32_t reviewMissions = 0;
};

inline constexpr unsigned kMissionJournalCapacity = 8;

struct MissionReceipt {
    uint32_t profileId = 0;
    uint32_t attemptId = 0;
    mission::MissionId missionId = mission::MissionId::NONE;
    uint8_t stars = 0;
    uint8_t evidence = 0;
    uint8_t bestStars = 0;
    uint32_t progressRevision = 0;
    uint64_t syncRevision = 0;
};

struct PendingLink {
    uint64_t transactionId = 0;
    uint32_t profileId = 0;
    uint8_t card = 0;
    char displayName[kNameBytes + 1]{};
};

struct ProfileState {
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint32_t activeId = 0;
    uint32_t reservedThrough = 0;
    uint64_t syncRevision = 0;
    Child children[kChildSlots]{};
    // Oldest to newest. A journal entry is also the receipt for that attempt.
    uint8_t missionJournalSize = 0;
    MissionReceipt missionJournal[kMissionJournalCapacity]{};
    PendingLink pendingLink{};
    uint64_t cloudAckRevision = 0;

    bool valid() const;
};

// Progress saved before each objective was worth one star (3 stars = win + bonus, "another approach"
// never awarded). Rewrites what the old firmware is known to have meant, notes the rest in
// reviewMissions, and moves the revisions on when a record changed so that it syncs again.
void upgradeObjectives(ProfileState& state);

// In-memory state. The caller owns authorization and durable transaction ordering.
class ProfileDirectory {
public:
    bool restore(const ProfileState& state);
    bool link(uint32_t id, uint8_t card, const char* name);
    bool selectCard(uint8_t card);
    mission::ProfileInfo active() const;
    bool read(uint32_t id, uint32_t generation,
              mission::ProgressView& out) const;
    const ProfileState& snapshot() const { return state_; }

private:
    ProfileState state_{};
};

}  // namespace profiles
