#ifndef MISSION_PORTS_H
#define MISSION_PORTS_H

#include "MissionTypes.h"

// What the mission engine needs from profile and storage code, which another developer builds.
// Tests use in-memory fakes; the robot later uses the durable implementation behind the same
// interface. Internal proposal (docs/firmware/MISSION_ENGINE.md), not a product contract.

namespace mission
{
struct ProfileInfo
{
    bool valid = false; // an authorized, linked child is active
    uint32_t robotId = 0;
    uint32_t generation = 0; // ownership/reset generation
    uint32_t profileId = 0;  // stable ID, not a slot
};

class ProfilePort
{
public:
    virtual ~ProfilePort() = default;
    virtual ProfileInfo active() = 0;
    // A new attempt ID, unique and reboot-safe. 0 = none available.
    virtual uint32_t allocateAttemptId() = 0;
};

struct ProgressView
{
    uint32_t revision = 0;
    uint8_t bestStars[MISSION_COUNT] = {}; // index = mission id - 1, 0..3
    uint16_t memory[MISSION_COUNT] = {};   // same index; Mission::begin's `saved`, robot only
};

struct Candidate
{
    AttemptKey key;
    uint8_t stars = 0;     // objectiveStars(evidence)
    uint8_t evidence = 0;  // OBJECTIVE_* bits met in this attempt
    uint32_t expectedRevision = 0;
    uint16_t memory = 0;   // kept only when the child has none for the mission yet; 0 = nothing
};

enum class CommitStatus : uint8_t
{
    PENDING,         // not durable yet: ask again with the same candidate
    COMMITTED,       // durable now, once
    ALREADY_APPLIED, // this key was applied earlier (a repeat or a reconciled uncertain write)
    CONFLICT,        // expectedRevision is out of date: re-read and resubmit
    FAILED           // could not be saved; nothing was applied
};

struct CommitReply
{
    CommitStatus status = CommitStatus::FAILED;
    uint32_t revision = 0; // after the commit
    uint8_t bestStars = 0; // best for the mission after the commit
};

class ProgressPort
{
public:
    virtual ~ProgressPort() = default;
    // Read-only progress of one child. False if it cannot be read.
    virtual bool read(uint32_t profileId, uint32_t generation, ProgressView &out) = 0;
    // Idempotent by candidate.key: repeating a call must never award twice, and a call after an
    // uncertain write answers for that key. The store merges the objectives per mission, derives
    // the best stars from them, and commits progress, unlocks and sync entry together.
    virtual CommitReply commit(const Candidate &candidate) = 0;
};
} // namespace mission

#endif // MISSION_PORTS_H
