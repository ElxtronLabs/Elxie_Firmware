#include "Mission12GoStop.h"

#include "Adventure1Config.h"

namespace mission
{
namespace
{
bool reached(Ms now, Ms deadline) { return (int32_t)(now - deadline) >= 0; }
bool moving(const Observation &o)
{
    const int16_t l = absOut(o.leftOut), r = absOut(o.rightOut);
    return (l > r ? l : r) >= cfg::ACTION_MIN_OUT;
}
bool still(const Observation &o) { return absOut(o.leftOut) <= cfg::REST_MAX_OUT && absOut(o.rightOut) <= cfg::REST_MAX_OUT; }
} // namespace

void Mission12GoStop::begin(Ms now, uint32_t seed, uint16_t)
{
    rng_ = seed | 1u;
    state_ = State::GAP;
    until_ = now + cfg::GOSTOP_START_MS;
    movingSince_ = 0;
    goOk_ = false;
    backSince_ = 0;
    backward_ = reversed_ = false;
    lastActive_ = now;
    clean_ = streak_ = bestStreak_ = misses_ = 0;
}

uint32_t Mission12GoStop::next(uint32_t lo, uint32_t hi)
{
    rng_ ^= rng_ << 13; // xorshift32
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return lo + rng_ % (hi - lo + 1);
}

void Mission12GoStop::endRound(Ms now, FeedbackKind result, MissionStep &out)
{
    if (result == FeedbackKind::ROUND_CLEAN)
    {
        clean_++;
        streak_++;
        if (streak_ > bestStreak_)
            bestStreak_ = streak_;
        misses_ = 0;
        reversed_ = reversed_ || backward_;
    }
    else
    {
        streak_ = 0;
        misses_++;
    }
    out.add(result, clean_);
    if (misses_ >= cfg::GOSTOP_MISSES_BEFORE_HINT && misses_ % cfg::GOSTOP_MISSES_BEFORE_HINT == 0)
        out.add(FeedbackKind::HINT_NUDGE, result == FeedbackKind::ROUND_MISS_STOP ? HINT_STOP : HINT_GO);
    state_ = State::GAP;
    until_ = now + cfg::GOSTOP_START_MS;
    if (clean_ >= cfg::GOSTOP_CLEAN_ROUNDS)
    {
        out.done = true;
        out.evidence = (uint8_t)(EVIDENCE_BASE | (reversed_ ? EVIDENCE_REVERSE : 0) |
                                 (bestStreak_ >= cfg::GOSTOP_STREAK_BONUS ? EVIDENCE_STREAK : 0));
    }
}

MissionStep Mission12GoStop::step(Ms now, const Observation &obs)
{
    MissionStep out;
    const bool back = classifyMotion(obs.leftOut, obs.rightOut) == Motion::BACKWARD;
    switch (state_)
    {
    case State::GAP:
        if (!reached(now, until_))
            break;
        state_ = State::GO;
        signalStart_ = now;
        until_ = now + next(cfg::GOSTOP_GO_MIN_MS, cfg::GOSTOP_GO_MAX_MS);
        movingSince_ = moving(obs) ? now : 0; // already rolling counts as reacting at once
        goOk_ = false;
        backSince_ = back ? now : 0;
        backward_ = false;
        out.add(FeedbackKind::SIGNAL_GO);
        break;

    case State::GO:
        if (moving(obs))
        {
            if (!movingSince_)
                movingSince_ = now;
            if (!goOk_ && since(now, movingSince_) >= cfg::ACTION_HOLD_MS &&
                since(movingSince_, signalStart_) <= cfg::GOSTOP_REACT_MS) // (wrap safe: movingSince_ >= signalStart_)
                goOk_ = true;
        }
        else
            movingSince_ = 0;
        if (!back)
            backSince_ = 0;
        else if (!backSince_)
            backSince_ = now;
        else if (since(now, backSince_) >= cfg::ACTION_HOLD_MS)
            backward_ = true;
        if (reached(now, until_)) // GO is over
        {
            if (!goOk_)
            {
                endRound(now, FeedbackKind::ROUND_MISS_GO, out);
                break;
            }
            state_ = State::STOP;
            signalStart_ = now;
            until_ = now + next(cfg::GOSTOP_STOP_MIN_MS, cfg::GOSTOP_STOP_MAX_MS);
            lastActive_ = now; // the child is rolling right now
            out.add(FeedbackKind::SIGNAL_STOP);
        }
        break;

    case State::STOP:
        if (!still(obs))
            lastActive_ = now;
        if (since(now, signalStart_) > cfg::GOSTOP_STOP_GRACE_MS && since(lastActive_, signalStart_) > cfg::GOSTOP_STOP_GRACE_MS)
        {
            endRound(now, FeedbackKind::ROUND_MISS_STOP, out); // still moving after the grace time
            break;
        }
        if (reached(now, until_))
            endRound(now, FeedbackKind::ROUND_CLEAN, out);
        break;
    }
    return out;
}
} // namespace mission
