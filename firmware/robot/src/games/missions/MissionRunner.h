#ifndef MISSION_RUNNER_H
#define MISSION_RUNNER_H

#include "Mission.h"
#include "Mission11ZoomZoom.h"
#include "Mission12GoStop.h"
#include "Mission13Park.h"
#include "Mission14Delivery.h"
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
    Mission *find(MissionId id);
    StepResult result(bool stop = false) const;
    StepResult evaluate(Ms now);

    ProfilePort *profile_ = nullptr;
    ProgressPort *progress_ = nullptr;
    Mission11ZoomZoom m11_;
    Mission12GoStop m12_;
    Mission13Park m13_;
    Mission14Delivery m14_;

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
};
} // namespace mission

#endif // MISSION_RUNNER_H
