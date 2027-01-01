#include "Mission4xRoad.h"

#include "Adventure4Config.h"

namespace mission
{
static uint8_t speedBit(uint8_t speed) { return speed >= 1 && speed <= cfg::ROAD_SPEEDS ? (uint8_t)(1u << speed) : 0; }

static uint8_t countBits(uint8_t v)
{
    uint8_t n = 0;
    for (; v; v &= (uint8_t)(v - 1))
        n++;
    return n;
}

void Mission4xRoad::begin(Ms now, uint32_t, uint16_t)
{
    met_ = evidence_ = 0;
    asking_ = nudged_ = running_ = goal_ = lostSeen_ = broken_ = further_ = blocked_ = resumed_ = false;
    speed_ = laps_ = curves_ = goalRuns_ = lapSpeeds_ = lapDirs_ = failSpeeds_ = tripCurves_ = 0;
    firstFinishMs_ = brokenMs_ = tripMs_ = 0;
    runStart_ = 0;
    lastProgress_ = now;
}

void Mission4xRoad::finish(MissionStep &out) const
{
    out.done = true;
    out.evidence = evidence_;
}

void Mission4xRoad::earn(MissionStep &out, uint8_t objectives)
{
    const uint8_t met = (uint8_t)(met_ | objectives);
    if (met == met_ || out.done)
        return;
    met_ = met;
    if (!(met_ & EVIDENCE_BASE))
    {
        out.add(FeedbackKind::ROAD_EXTRA); // kept until the win
        return;
    }
    evidence_ = met_;
    out.add(FeedbackKind::ROAD_STARS, objectiveStars(evidence_));
    // 4.5-4.7: the bonus can come before the second star, so play goes on until all three are won (or LEAVE)
    const bool all = id_ == MissionId::M4_5 || id_ == MissionId::M4_6 || id_ == MissionId::M4_7;
    if (all ? evidence_ == OBJECTIVE_MASK : (evidence_ & EVIDENCE_BONUS) != 0)
        finish(out);
}

// 4.2, 4.5, 4.6: the run just completed another lap.
void Mission4xRoad::lap(int32_t turned, MissionStep &out)
{
    out.add(FeedbackKind::ROAD_LAP, laps_);
    lapDirs_ |= turned > 0 ? 1 : 2;
    lapSpeeds_ |= speedBit(speed_);
    uint8_t got = 0;
    if (id_ == MissionId::M4_2)
    {
        got = EVIDENCE_BASE;
        if (laps_ >= cfg::ROAD_LAPS_BONUS)
            got |= EVIDENCE_BONUS;
    }
    else
    {
        for (uint8_t s = (uint8_t)(speed_ + 1); s <= cfg::ROAD_SPEEDS; s++)
            if (failSpeeds_ & speedBit(s))
                got |= EVIDENCE_BASE; // a faster speed had left the road
        if (id_ == MissionId::M4_5 && (failSpeeds_ & speedBit((uint8_t)(speed_ + 1))))
            got |= EVIDENCE_BONUS;
        if (id_ == MissionId::M4_6 && ((met_ | got) & EVIDENCE_BASE) && countBits(lapSpeeds_) >= 2)
            got |= EVIDENCE_BONUS;
        // a tight circle, where only Slow stays: Slow after both faster speeds have left it
        const uint8_t faster = speedBit(2) | speedBit(3);
        if (id_ == MissionId::M4_6 && speed_ == 1 && (failSpeeds_ & faster) == faster)
            got |= EVIDENCE_BONUS;
    }
    if (id_ != MissionId::M4_5 && lapDirs_ == 3)
        got |= EVIDENCE_OTHER;
    earn(out, got);
}

void Mission4xRoad::live(Ms now, const RoadState &road, MissionStep &out)
{
    if (!running_ || !road.following)
        return;
    if (road.curves > curves_)
        curves_ = road.curves;
    // A lap ends where it began: at the start line (a strip of tape across the road) if there is one, which is exact.
    // The heading alone is not: on an uneven circle it can be all the way round before ELXIE is.
    const int32_t since0 = road.turnDeg - lapFrom_;
    const int32_t turned = since0 < 0 ? -since0 : since0;
    bool lapDone = false;
    if (road.marks != marks_)
    {
        marks_ = road.marks;
        lapDone = turned >= cfg::ROAD_LINE_MIN_DEG;
        if (lapDone || !lined_)
            lapFrom_ = road.turnDeg; // the first time over the line starts the lap
        lined_ = true;
    }
    else if (turned >= (lined_ ? cfg::ROAD_LINE_MISS_DEG : cfg::ROAD_LAP_DEG) + (road.crossing ? cfg::ROAD_LINE_WAIT_DEG : 0))
    {
        lapDone = true;
        lapFrom_ += since0 < 0 ? -360 : 360;
    }
    if (lapDone && laps_ < 255)
    {
        laps_++;
        if (id_ == MissionId::M4_2 || id_ == MissionId::M4_5 || id_ == MissionId::M4_6)
        {
            lastProgress_ = now;
            lap(road.turnDeg, out);
        }
    }
    if (id_ == MissionId::M4_1 && resumed_ && since(now, runStart_) >= cfg::ROAD_RESUME_MS)
    {
        resumed_ = false;
        earn(out, EVIDENCE_OTHER);
    }
    if (id_ == MissionId::M4_1 && !goal_ && since(now, runStart_) >= cfg::ROAD_GOAL_MS)
    {
        goal_ = true;
        lastProgress_ = now;
        if (goalRuns_ < 255)
            goalRuns_++;
        out.add(FeedbackKind::ROAD_GOAL, (uint8_t)(cfg::ROAD_GOAL_MS / 1000));
        const bool had = evidence_ != 0;
        if (lostSeen_)
            earn(out, EVIDENCE_BASE); // the lost check came first
        if (had && goalRuns_ >= 2)
        {
            out.add(FeedbackKind::ROAD_ASK);
            asking_ = true;
        }
    }
}

void Mission4xRoad::ended(const RoadEvent &e, MissionStep &out)
{
    running_ = false;
    // 4.7: the runs around a toll gate are one trip
    const uint32_t followMs = e.followMs + (id_ == MissionId::M4_7 && resumed_ ? tripMs_ : 0);
    const bool counted = followMs >= cfg::ROAD_MIN_MS;
    const uint8_t secs = (uint8_t)(followMs / 1000 > 255 ? 255 : followMs / 1000);
    const uint8_t before = met_;
    bool progress = false;
    if (id_ == MissionId::M4_1 || id_ == MissionId::M4_7)
    {
        blocked_ = e.end == RoadEnd::BLOCKED && (counted || resumed_);
        if (blocked_)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_BLOCK);
        }
    }
    switch (id_)
    {
    case MissionId::M4_1:
        if (e.end == RoadEnd::LOST)
        {
            progress = !lostSeen_;
            lostSeen_ = true;
            out.add(FeedbackKind::ROAD_LOST, speed_);
            if (goalRuns_)
                earn(out, EVIDENCE_BASE);
        }
        break;
    case MissionId::M4_3:
        if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            uint8_t got = EVIDENCE_BASE;
            if (curves_ >= cfg::ROAD_CURVES_BEND)
                got |= EVIDENCE_OTHER;
            if (!firstFinishMs_)
                firstFinishMs_ = e.followMs;
            else if ((uint64_t)e.followMs * 100u >= (uint64_t)firstFinishMs_ * cfg::ROAD_LONGER_PCT)
                got |= EVIDENCE_BONUS;
            earn(out, got);
        }
        break;
    case MissionId::M4_4:
        if (e.end == RoadEnd::LOST && counted)
        {
            progress = !broken_;
            if (broken_ && e.followMs >= brokenMs_ + cfg::ROAD_FURTHER_MS)
                progress = further_ = true; // past the first break, lost at the second one
            if (!broken_ || e.followMs > brokenMs_)
                brokenMs_ = e.followMs;
            broken_ = true;
            out.add(FeedbackKind::ROAD_LOST, speed_);
        }
        else if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            if (broken_)
            {
                const bool had = evidence_ != 0;
                earn(out, (uint8_t)(EVIDENCE_BASE | (further_ ? EVIDENCE_OTHER : 0)));
                broken_ = further_ = false;
                if (had)
                {
                    out.add(FeedbackKind::ROAD_ASK);
                    asking_ = true;
                }
            }
        }
        break;
    case MissionId::M4_5:
    case MissionId::M4_6:
        if (e.end == RoadEnd::LOST && counted && laps_ == 0)
        {
            progress = !(failSpeeds_ & speedBit(speed_));
            // this speed failed after a lap at a lower one
            const bool climbed = (lapSpeeds_ & (uint8_t)(speedBit(speed_) - 1)) != 0;
            failSpeeds_ |= speedBit(speed_);
            out.add(FeedbackKind::ROAD_LOST, speed_);
            if (id_ == MissionId::M4_5 && climbed)
                earn(out, EVIDENCE_OTHER);
        }
        break;
    case MissionId::M4_7:
    {
        const uint8_t earlier = resumed_ ? tripCurves_ : 0;
        const uint8_t curves = (uint8_t)(earlier + curves_ > 255 ? 255 : earlier + curves_);
        if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            earn(out, (uint8_t)(EVIDENCE_BASE | (resumed_ ? EVIDENCE_OTHER : 0) |
                                (curves >= cfg::ROAD_CURVES_BONUS ? EVIDENCE_BONUS : 0)));
        }
        tripMs_ = blocked_ ? followMs : 0;
        tripCurves_ = blocked_ ? curves : 0;
        break;
    }
    default: // M4_2: laps are judged while following
        break;
    }
    if (!progress && met_ == before && !out.done && !(id_ == MissionId::M4_2 && laps_))
        out.add(FeedbackKind::ROAD_TRY, (uint8_t)e.end);
}

MissionStep Mission4xRoad::step(Ms now, const Observation &obs)
{
    MissionStep out;
    const RoadEvent &e = obs.roadEvent;
    if (running_ && obs.road.curves > curves_)
        curves_ = obs.road.curves; // also on the step that ends the run (the last curve closes then)
    switch (e.kind)
    {
    case RoadEvent::Kind::START:
        running_ = true;
        speed_ = e.speed;
        runStart_ = now;
        laps_ = curves_ = 0;
        marks_ = 0;
        lined_ = false;
        lapFrom_ = 0;
        goal_ = false;
        asking_ = false;
        resumed_ = blocked_;
        blocked_ = false;
        lastProgress_ = now;
        nudged_ = false;
        break;
    case RoadEvent::Kind::END:
        if (running_)
        {
            lastProgress_ = now;
            ended(e, out);
        }
        break;
    case RoadEvent::Kind::ANSWER:
        if (asking_)
        {
            asking_ = false;
            lastProgress_ = now;
            if (e.yes)
                earn(out, EVIDENCE_BONUS);
        }
        break;
    case RoadEvent::Kind::LEAVE:
        if (evidence_)
            finish(out);
        return out;
    case RoadEvent::Kind::NONE:
        break;
    }
    if (out.done)
        return out;
    live(now, obs.road, out);
    if (out.done)
        return out;
    if (!running_ && !asking_ && !nudged_ && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        nudged_ = true;
        out.add(FeedbackKind::HINT_NUDGE, 0);
    }
    return out;
}
} // namespace mission
