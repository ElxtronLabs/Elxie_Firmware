#ifndef MISSION_TYPES_H
#define MISSION_TYPES_H

#include <stdint.h>

// Types shared by the mission engine. Pure C++ (no Arduino, no transport, no storage, no motors):
// time comes in as a monotonic millisecond count and the world as typed observations.
// See docs/firmware/MISSION_ENGINE.md.

namespace mission
{
typedef uint32_t Ms;
inline Ms since(Ms now, Ms then) { return now - then; } // wrap-safe

// Missions are numbered 1..22 in play order: 1.1 = 1 ... 1.4 = 4, 2.1 = 5 ... 2.6 = 10,
// 3.1 = 11 ... 3.5 = 15, 4.1 = 16 ... 4.7 = 22 (Game Guide).
enum class MissionId : uint8_t
{
    NONE = 0,
    M1_1 = 1, M1_2, M1_3, M1_4,
    M2_1, M2_2, M2_3, M2_4, M2_5, M2_6,
    M3_1, M3_2, M3_3, M3_4, M3_5,
    M4_1, M4_2, M4_3, M4_4, M4_5, M4_6, M4_7
};
constexpr uint8_t MISSION_COUNT = 22;

// Who, on which robot generation, did which mission, in which attempt. Immutable once begun.
struct AttemptKey
{
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint32_t profileId = 0;
    uint32_t attemptId = 0;
    MissionId missionId = MissionId::NONE;

    bool operator==(const AttemptKey &o) const
    {
        return robotId == o.robotId && generation == o.generation && profileId == o.profileId &&
               attemptId == o.attemptId && missionId == o.missionId;
    }
    bool operator!=(const AttemptKey &o) const { return !(*this == o); }
};

// What the robot observed since the last step. Wheel values are what the motion gate let through
// (-255..255), not what the stick asked for: a rejected command earns nothing.
struct Observation
{
    int16_t leftOut = 0;
    int16_t rightOut = 0;
    bool yawValid = false;   // gyro available and fresh
    int16_t yawRateDps = 0;  // degrees per second, positive = turning left (counter-clockwise)
    bool touch = false;      // head touch pad pressed
    int16_t distanceCm = -1; // front distance sensor in cm; <= 0 = no echo
    bool bump = false;       // sudden motion felt by the IMU
};

enum class Phase : uint8_t
{
    IDLE,       // no attempt
    PREPARING,  // ELXIE introduces the mission
    RUNNING,    // the child plays
    EVALUATING, // outcome submitted, waiting for the durable commit
    COMPLETED,  // committed
    CANCELLED,  // unfinished work invalidated
    FAILED      // the outcome could not be saved
};

enum class FeedbackKind : uint8_t
{
    INVITE,       // arg: mission id
    ACTION_SEEN,  // arg: action id of the mission
    HINT_NUDGE,   // arg: the action the child has not done yet
    HINT_EXAMPLE, // arg: the same action, shown as an example
    CELEBRATE,    // arg: stars (1..3)
    SAVE_PROBLEM,
    SIGNAL_GO,        // 1.2: the green signal
    SIGNAL_STOP,      // 1.2: the red signal
    ROUND_CLEAN,      // 1.2: arg = clean rounds so far
    ROUND_MISS_GO,    // 1.2: did not drive on GO; arg = clean rounds so far
    ROUND_MISS_STOP,  // 1.2: did not stop on STOP; arg = clean rounds so far
    PARK_OK,          // 1.3: a clean park; arg = parks so far (1 or 2)
    PARK_BUMP,        // 1.3: bumped the wall; park again gently
    DELIVERY_SHORT,   // 1.4: stopped before the set distance
    DELIVERY_LONG,    // 1.4: went past the set distance
    DELIVERY_OK       // 1.4: delivered; arg = 1 for a gentle stop, 0 otherwise
};

struct Feedback
{
    FeedbackKind kind = FeedbackKind::INVITE;
    uint8_t arg = 0;
};

// What a step asks the robot to do. Missions never drive: they watch the child drive.
struct StepResult
{
    static constexpr uint8_t MAX_FEEDBACK = 4;
    Phase phase = Phase::IDLE;
    bool manualDriveAllowed = false; // the remote may drive (only while RUNNING)
    bool stopMotion = false;         // stop the wheels now
    // 0 = Free Ride defaults. Otherwise the mission needs to drive closer to an obstacle than Free
    // Ride allows: forward is still blocked by the gate, at this distance, with no automatic back-off.
    uint8_t obstacleStopCm = 0;
    uint8_t obstacleClearCm = 0;
    uint8_t stars = 0;               // valid in COMPLETED
    uint8_t feedbackCount = 0;
    Feedback feedback[MAX_FEEDBACK];

    void add(FeedbackKind kind, uint8_t arg = 0)
    {
        if (feedbackCount < MAX_FEEDBACK)
        {
            feedback[feedbackCount].kind = kind;
            feedback[feedbackCount].arg = arg;
            feedbackCount++;
        }
    }
};
} // namespace mission

#endif // MISSION_TYPES_H
