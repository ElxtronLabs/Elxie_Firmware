#ifndef MISSION_H
#define MISSION_H

#include "MissionTypes.h"

namespace mission
{
// One mission's rules. Fixed-size state, no allocation, no I/O. The runner owns the lifecycle,
// the attempt identity and the commit; a mission only watches the observations.
struct MissionStep
{
    bool done = false;     // the child has met the goal; evidence is the candidate outcome
    uint8_t evidence = 0;  // OBJECTIVE_* bits met in this attempt
    uint16_t memory = 0;   // what later attempts compare with (see begin); 0 = nothing to remember
    uint8_t feedbackCount = 0;
    Feedback feedback[StepResult::MAX_FEEDBACK];

    void add(FeedbackKind kind, uint8_t arg = 0)
    {
        if (feedbackCount < StepResult::MAX_FEEDBACK)
        {
            feedback[feedbackCount].kind = kind;
            feedback[feedbackCount].arg = arg;
            feedbackCount++;
        }
    }
};

class Mission
{
public:
    virtual ~Mission() = default;
    virtual MissionId id() const = 0;
    // seed: differs per attempt, for missions that vary. saved: the memory this child's earlier attempts
    // stored for this mission (the first one wins and is never replaced); 0 = none.
    virtual void begin(Ms now, uint32_t seed, uint16_t saved) = 0;
    virtual MissionStep step(Ms now, const Observation &obs) = 0;
    // Missions that approach an obstacle on purpose ask for a closer collision stop (0 = default).
    virtual uint8_t obstacleStopCm() const { return 0; }
    virtual uint8_t obstacleClearCm() const { return 0; }
};
} // namespace mission

#endif // MISSION_H
