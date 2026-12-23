#include "Mission11ZoomZoom.h"

#include "Adventure1Config.h"

namespace mission
{
void Mission11ZoomZoom::begin(Ms now, uint32_t, uint16_t saved)
{
    seen_ = 0;
    opening_ = 0;
    saved_ = saved;
    current_ = Motion::REST;
    currentSince_ = now;
    moved_ = false;
    lastStep_ = now;
    spinMilliDeg_ = 0;
    notSpinningSince_ = now;
    lastProgress_ = now;
    hintLevel_ = 0;
}

void Mission11ZoomZoom::markSeen(Action a, Ms now, MissionStep &out)
{
    if (seen_ & (1u << a))
        return;
    seen_ |= (uint8_t)(1u << a);
    if (!opening_)
        opening_ = (uint8_t)(a + 1); // always a drive: a stop only counts after one
    lastProgress_ = now;
    hintLevel_ = 0;
    out.add(FeedbackKind::ACTION_SEEN, a);
}

void Mission11ZoomZoom::trackSpin(Ms now, const Observation &obs)
{
    const Ms dt = since(now, lastStep_);
    const bool spinning = isSpotTurn(obs.leftOut, obs.rightOut) && obs.yawValid;
    if (!spinning)
    {
        if (since(now, notSpinningSince_) >= cfg::SPIN_BREAK_MS)
            spinMilliDeg_ = 0;
        return;
    }
    notSpinningSince_ = now;
    const int32_t part = (int32_t)obs.yawRateDps * (int32_t)(dt > cfg::YAW_MAX_DT_MS ? cfg::YAW_MAX_DT_MS : dt);
    // a change of direction starts the count again
    if ((part > 0 && spinMilliDeg_ < 0) || (part < 0 && spinMilliDeg_ > 0))
        spinMilliDeg_ = 0;
    spinMilliDeg_ += part;
    const int32_t mag = spinMilliDeg_ < 0 ? -spinMilliDeg_ : spinMilliDeg_;
    if (mag >= cfg::SPIN_MIN_MILLIDEG)
        seen_ |= (uint8_t)(1u << SPIN); // the bonus is silent until the mission ends
}

void Mission11ZoomZoom::hints(Ms now, MissionStep &out)
{
    // ELXIE waits, then nudges toward an action not done yet, then shows an example; never the answer.
    uint8_t missing = ACTION_COUNT;
    for (uint8_t a = 0; a <= STOP; a++)
        if (!(seen_ & (1u << a)))
        {
            missing = a;
            break;
        }
    if (missing == ACTION_COUNT)
        return;
    const Ms idle = since(now, lastProgress_);
    if (hintLevel_ < 2 && idle >= cfg::HINT_EXAMPLE_MS)
    {
        hintLevel_ = 2;
        out.add(FeedbackKind::HINT_EXAMPLE, missing);
    }
    else if (hintLevel_ < 1 && idle >= cfg::HINT_NUDGE_MS)
    {
        hintLevel_ = 1;
        out.add(FeedbackKind::HINT_NUDGE, missing);
    }
}

MissionStep Mission11ZoomZoom::step(Ms now, const Observation &obs)
{
    MissionStep out;
    trackSpin(now, obs);

    const Motion m = classifyMotion(obs.leftOut, obs.rightOut);
    if (m != current_)
    {
        current_ = m;
        currentSince_ = now;
    }
    const Ms held = since(now, currentSince_);
    if (held >= cfg::ACTION_HOLD_MS)
    {
        switch (m)
        {
        case Motion::FORWARD: markSeen(FORWARD, now, out); moved_ = true; break;
        case Motion::BACKWARD: markSeen(BACKWARD, now, out); moved_ = true; break;
        case Motion::LEFT: markSeen(LEFT, now, out); moved_ = true; break;
        case Motion::RIGHT: markSeen(RIGHT, now, out); moved_ = true; break;
        default: break;
        }
    }
    if (m == Motion::REST && moved_ && held >= cfg::STOP_HOLD_MS)
        markSeen(STOP, now, out);

    lastStep_ = now;

    if ((seen_ & BASE_MASK) == BASE_MASK)
    {
        out.done = true;
        out.evidence = (uint8_t)(EVIDENCE_BASE | (saved_ && saved_ != opening_ ? EVIDENCE_OPENING : 0) |
                                 ((seen_ & (1u << SPIN)) ? EVIDENCE_SPIN : 0));
        out.memory = opening_;
        return out;
    }
    hints(now, out);
    return out;
}
} // namespace mission
