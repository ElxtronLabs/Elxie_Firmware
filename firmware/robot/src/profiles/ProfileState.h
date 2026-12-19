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
    uint64_t programIds[kProgramSlots]{};
};

struct ProfileState {
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint32_t activeId = 0;
    uint32_t reservedThrough = 0;
    uint64_t syncRevision = 0;
    Child children[kChildSlots]{};

    bool valid() const;
};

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
