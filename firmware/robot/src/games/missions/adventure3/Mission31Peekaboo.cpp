#include "Mission31Peekaboo.h"

namespace mission
{
void Mission31Peekaboo::begin(Ms now, uint32_t)
{
    sight_.reset();
    count_ = stars_ = 0;
    asking_ = nudged_ = false;
    lastProgress_ = now;
}

void Mission31Peekaboo::finish(MissionStep &out) const
{
    out.done = true;
    out.stars = stars_;
    out.evidence = (uint8_t)(EVIDENCE_BASE | (stars_ >= 3 ? EVIDENCE_DIFFERENT : 0));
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
            stars_ = 3;
            out.add(FeedbackKind::SENSE_STARS, stars_);
            finish(out);
            return out;
        }
        break;
    case SenseEvent::Kind::LEAVE:
        if (stars_)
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
                if (!stars_)
                {
                    stars_ = 1;
                    out.add(FeedbackKind::SENSE_STARS, stars_);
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
