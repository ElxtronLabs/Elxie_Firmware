#include "Mission32Freeze.h"

namespace mission
{
void Mission32Freeze::begin(Ms now, uint32_t, uint16_t)
{
    sight_.reset();
    round_ = correct_ = evidence_ = 0;
    lastWon_ = nudged_ = false;
    lastProgress_ = now;
}

void Mission32Freeze::finish(MissionStep &out) const
{
    out.done = true;
    out.evidence = evidence_;
}

MissionStep Mission32Freeze::step(Ms now, const Observation &obs)
{
    MissionStep out;
    if (obs.sense.kind == SenseEvent::Kind::LEAVE)
    {
        if (evidence_)
            finish(out);
        return out;
    }

    const SightTracker::Update u = sight_.update(now, obs);
    if (u.gone && sight_.wasMoving() && sight_.heldMs() >= cfg::FREEZE_RED_MIN_MS)
    {
        lastProgress_ = now;
        nudged_ = false;
        round_++;
        const bool ok = !sight_.late() && sight_.stoppedInTime() && !sight_.moved();
        if (ok)
        {
            correct_++;
            out.add(FeedbackKind::FREEZE_OK, round_);
        }
        else
        {
            if (sight_.late())
                out.add(FeedbackKind::SENSE_TOO_CLOSE);
            out.add(FeedbackKind::FREEZE_MISS, round_);
        }
        if (round_ >= cfg::FREEZE_ROUNDS)
        {
            out.add(FeedbackKind::FREEZE_GAME, correct_);
            const bool won = correct_ >= cfg::FREEZE_WIN;
            round_ = correct_ = 0;
            if (won)
            {
                const bool twice = lastWon_;
                lastWon_ = true;
                if (twice || !evidence_)
                {
                    evidence_ |= (uint8_t)(EVIDENCE_BASE | (twice ? EVIDENCE_TWICE : 0));
                    out.add(FeedbackKind::SENSE_STARS, objectiveStars(evidence_));
                }
                if (twice)
                {
                    finish(out);
                    return out;
                }
            }
            else
            {
                lastWon_ = false;
            }
        }
    }
    if (!nudged_ && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        nudged_ = true;
        out.add(FeedbackKind::HINT_NUDGE, 0);
    }
    return out;
}
} // namespace mission
