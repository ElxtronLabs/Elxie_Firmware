#pragma once

#include "../games/missions/Ports.h"

namespace profiles {

inline constexpr unsigned kChildSlots = 2;
inline constexpr unsigned kProgramSlots = 8;
inline constexpr unsigned kNameBytes = 64;
inline constexpr unsigned kCardPatterns = 32;

struct Child {
    missions::ProfileId id = 0;
    uint8_t card = 0;
    char displayName[kNameBytes + 1]{};
    missions::ProgressView progress{};
    missions::EvidenceMask evidence[missions::kMissionCount]{};
    uint8_t petScore = 0;
    uint32_t rewards = 0;
    uint64_t programIds[kProgramSlots]{};
};

struct ProfileState {
    missions::RobotId robotId = 0;
    missions::Generation generation = 0;
    missions::ProfileId activeId = 0;
    missions::AttemptId reservedThrough = 0;
    uint64_t syncRevision = 0;
    Child children[kChildSlots]{};

    bool valid() const;
};

// In-memory state. The caller owns authorization and durable transaction ordering.
class ProfileDirectory {
public:
    bool restore(const ProfileState& state);
    bool link(missions::ProfileId id, uint8_t card, const char* name);
    bool selectCard(uint8_t card);
    missions::ActiveProfile active() const;
    bool read(missions::ProfileId id, missions::Generation generation,
              missions::ProgressView& out) const;
    const ProfileState& snapshot() const { return state_; }

private:
    ProfileState state_{};
};

}  // namespace profiles
