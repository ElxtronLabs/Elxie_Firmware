#pragma once

#include <stdint.h>

// Internal C++17 interface proposed in docs/firmware/MISSION_ENGINE.md.
// Value widths are provisional. Never serialize these structs as raw bytes.
namespace missions {

using RobotId = uint64_t;
using ProfileId = uint64_t;
using Generation = uint64_t;
using AttemptId = uint64_t;
using Revision = uint64_t;
using EvidenceMask = uint32_t;
using MissionId = uint8_t;

inline constexpr MissionId kMissionCount = 22;

struct ActiveProfile {
    bool valid = false;
    RobotId robotId = 0;
    Generation generation = 0;
    ProfileId profileId = 0;
};

struct AttemptKey {
    RobotId robotId = 0;
    Generation generation = 0;
    ProfileId profileId = 0;
    AttemptId attemptId = 0;
    MissionId missionId = 0;  // 1..22, in curriculum order
};

struct ProgressView {
    Revision revision = 0;  // per child's progress, separate from sync cursor
    uint8_t bestStars[kMissionCount] = {};  // index = missionId - 1
};

struct Candidate {
    AttemptKey key{};
    uint8_t stars = 0;  // only 1..3 can be submitted
    EvidenceMask evidenceMask = 0;
    Revision expectedRevision = 0;
};

enum class CommitStatus : uint8_t {
    PENDING, COMMITTED, ALREADY_APPLIED, CONFLICT, FAILED
};

// Called by the activity loop. Implementations must not wait for flash I/O.
struct ProfilePort {
    virtual ~ProfilePort() = default;
    // Return invalid while unlinked, switching or recovering.
    virtual ActiveProfile active() const = 0;
    // Reboot-safe, single-use ID from a reserved range. Zero means unavailable.
    virtual AttemptId allocateAttemptId() = 0;
};

struct ProgressPort {
    virtual ~ProgressPort() = default;
    // The caller must ignore out on failure.
    virtual bool read(ProfileId profileId, Generation generation, ProgressView& out) const = 0;
    // One outstanding attempt. Copy the candidate before returning PENDING.
    // Poll with identical contents, even during a switch. Never requeue a poll.
    // Resolve duplicate keys before testing revision. Only CONFLICT permits
    // refreshing expectedRevision. Uncertain writes remain PENDING.
    virtual CommitStatus commit(const Candidate& candidate) = 0;
};

}  // namespace missions
