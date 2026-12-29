#include "SightTracker.h"

#include "../MotionClassifier.h"

namespace mission
{
void SightTracker::reset()
{
    *this = SightTracker();
}

SightTracker::Update SightTracker::update(Ms now, const Observation &obs)
{
    Update u;
    if (!obs.selfDriving)
    {
        reset(); // ELXIE waits, asks or the child edits: nothing to judge
        return u;
    }
    const bool moving = classifyMotion(obs.leftOut, obs.rightOut) != Motion::REST;
    if (moving)
    {
        everMoved_ = true;
        lastBackward_ = (int32_t)obs.leftOut + obs.rightOut < 0;
        lastMovingAt_ = now;
    }
    const bool valid = obs.distanceCm > 0;
    const bool near = valid && obs.distanceCm <= cfg::SEE_CM;
    const bool far = !valid || obs.distanceCm > cfg::SEE_CLEAR_CM;

    if (!inSight_ && near)
    {
        inSight_ = true;
        u.seen = true;
        seenAt_ = now;
        firstCm_ = obs.distanceCm;
        wasMoving_ = everMoved_ && since(now, lastMovingAt_) <= cfg::SEE_MOVING_RECENT_MS;
        backward_ = lastBackward_;
        stopped_ = !moving;
        stopMs_ = 0;
        moved_ = false;
        farPending_ = false;
        heldMs_ = 0;
        if (stopped_)
            u.stopped = wasMoving_; // stopped in this very step (an already still ELXIE did not "stop")
        return u;
    }
    if (!inSight_)
        return u;

    if (!stopped_ && !moving)
    {
        stopped_ = true;
        stopMs_ = since(now, seenAt_);
        u.stopped = true;
    }
    else if (stopped_ && moving && !moved_)
    {
        moved_ = true;
        u.moved = true;
    }

    if (far)
    {
        if (!farPending_)
        {
            farPending_ = true;
            farSince_ = now;
        }
        if (since(now, farSince_) >= cfg::SEE_CLEAR_HOLD_MS)
        {
            inSight_ = false;
            heldMs_ = since(farSince_, seenAt_);
            u.gone = true;
        }
    }
    else
    {
        farPending_ = false;
    }
    return u;
}
} // namespace mission
