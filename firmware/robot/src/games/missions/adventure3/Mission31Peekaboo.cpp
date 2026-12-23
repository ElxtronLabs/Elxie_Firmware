#include "Mission31Peekaboo.h"

namespace mission
{
void Mission31Peekaboo::begin(Ms now, uint32_t, uint16_t)
{
    sight_.reset();
    count_ = evidence_ = 0;
    asking_ = nudged_ = false;
    lastProgress_ = now;
}

void Mission31Peekaboo::finish(MissionStep &out) const
{
    out.done = true;
    out.evidence = evidence_;
}

MissionStep Mission31Peekaboo::step(Ms now, const Observation &obs)
{
    MissionStep out;
    switch (obs.sense.kind)
    {
    case SenseEvent::Kind::ANSWER:
        if (!asking_)
            break;
        asking_ = false;
        lastProgress_ = now;
        if (obs.sense.yes)
        {
            evidence_ |= EVIDENCE_DIFFERENT;
            out.add(FeedbackKind::SENSE_STARS, objectiveStars(evidence_));
            finish(out);
            return out;
        }
        break;
    case SenseEvent::Kind::LEAVE:
        if (evidence_)
            finish(out);
        return out;
    default:
        break;
    }

    const SightTracker::Update u = sight_.update(now, obs);
    if (u.stopped && sight_.wasMoving())
    {
        lastProgress_ = now;
        nudged_ = false;
        if (sight_.late())
        {
            out.add(FeedbackKind::SENSE_TOO_CLOSE);
        }
        else if (sight_.stoppedInTime())
        {
            if (count_ < 255)
                count_++;
            out.add(FeedbackKind::SENSE_SEEN, count_);
            if (count_ >= cfg::PEEKABOO_WIN)
            {
                if (!evidence_)
                {
                    evidence_ = EVIDENCE_BASE;
                    out.add(FeedbackKind::SENSE_STARS, objectiveStars(evidence_));
                }
                out.add(FeedbackKind::SENSE_ASK);
                asking_ = true;
            }
        }
    }
    if (!asking_ && !nudged_ && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        nudged_ = true;
        out.add(FeedbackKind::HINT_NUDGE, 0);
    }
    return out;
}
} // namespace mission
