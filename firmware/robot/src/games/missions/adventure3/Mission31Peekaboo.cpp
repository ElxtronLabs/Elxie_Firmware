#include "Mission31Peekaboo.h"

namespace mission
{
void Mission31Peekaboo::begin(Ms now, uint32_t, uint16_t)
{
    sight_.reset();
    count_ = met_ = evidence_ = 0;
    asking_ = nudged_ = false;
    lastProgress_ = now;
}

void Mission31Peekaboo::finish(MissionStep &out) const
{
    out.done = true;
    out.evidence = evidence_;
}

void Mission31Peekaboo::earn(MissionStep &out, uint8_t objectives)
{
    const uint8_t met = (uint8_t)(met_ | objectives);
    if (met == met_)
        return;
    met_ = met;
    if (!(met_ & EVIDENCE_BASE))
    {
        out.add(FeedbackKind::SENSE_EXTRA); // kept until the win
        return;
    }
    evidence_ = met_;
    out.add(FeedbackKind::SENSE_STARS, objectiveStars(evidence_));
    if (evidence_ & EVIDENCE_DIFFERENT)
        finish(out);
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
            earn(out, EVIDENCE_DIFFERENT);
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
                earn(out, EVIDENCE_BASE);
                out.add(FeedbackKind::SENSE_ASK);
                asking_ = true;
            }
        }
    }
    if (u.gone && sight_.wasMoving() && !sight_.late() && sight_.stoppedInTime() && !sight_.moved() &&
        sight_.heldMs() >= cfg::PEEKABOO_LONG_MS)
    {
        lastProgress_ = now;
        earn(out, EVIDENCE_LONG);
    }
    if (!asking_ && !nudged_ && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        nudged_ = true;
        out.add(FeedbackKind::HINT_NUDGE, 0);
    }
    return out;
}
} // namespace mission
