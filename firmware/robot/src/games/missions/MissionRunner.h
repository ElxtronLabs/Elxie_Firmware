#ifndef MISSION_RUNNER_H
#define MISSION_RUNNER_H

#include "Mission.h"
#include "adventure1/Adventure1.h"
#include "adventure2/Adventure2.h"
#include "adventure3/Adventure3.h"
#include "adventure4/Adventure4.h"
#include "Ports.h"

namespace mission
{
// Runs one attempt at a time: Begin (startAttempt) -> Step -> Finish (commit) / Cancel.
// Lifecycle (ARCHITECTURE §7): preparing -> running -> evaluating -> completed, or cancelled / failed.
// The runner never awards anything itself: a result counts only when ProgressPort commits it, and
// success feedback follows the commit, never precedes it.
class MissionRunner
{
public:
    enum class BeginResult : uint8_t { OK, NO_PROFILE, UNKNOWN_MISSION, LOCKED, BUSY, STORE_ERROR };

    MissionRunner() = default;
    MissionRunner(const MissionRunner &) = delete; // the mission object lives inside this one
    MissionRunner &operator=(const MissionRunner &) = delete;
    ~MissionRunner() { release(); }

    void begin(ProfilePort *profile, ProgressPort *progress);

    // Start an attempt for the active child. Nothing is stored yet.
    BeginResult startAttempt(MissionId mission, Ms now);
    // Call every loop pass with the latest observation.
    StepResult step(Ms now, const Observation &obs);
    // Invalidate unfinished work. A result that is already being committed is not cancelled.
    StepResult cancel(Ms now);

    Phase phase() const { return phase_; }
    const AttemptKey &key() const { return key_; }
    bool busy() const { return phase_ == Phase::PREPARING || phase_ == Phase::RUNNING || phase_ == Phase::EVALUATING; }

private:
    Mission *find(MissionId id); // builds the mission (only while no attempt is active)
    void release();
    StepResult result(bool stop = false) const;
    StepResult evaluate(Ms now);

    ProfilePort *profile_ = nullptr;
    ProgressPort *progress_ = nullptr;
    // The mission of the current attempt lives here: one block, large enough for the biggest
    // mission of any adventure (add each adventure's Storage to this list as it is written).
    std::aligned_union_t<1, adventure1::Storage, adventure2::Storage, adventure3::Storage, adventure4::Storage> storage_;
    Mission *live_ = nullptr; // the object built in storage_, if any

    Phase phase_ = Phase::IDLE;
    Mission *mission_ = nullptr;
    AttemptKey key_;
    Ms phaseSince_ = 0;
    Candidate candidate_;
    uint8_t conflicts_ = 0;
    bool detached_ = false;     // the active child changed while the result was being committed
    bool warned_ = false;
    bool invited_ = false;
    uint8_t stars_ = 0;
    uint16_t saved_ = 0;        // the child's stored memory for this mission
};
} // namespace mission

#endif // MISSION_RUNNER_H
