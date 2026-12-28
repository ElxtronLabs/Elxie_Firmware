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

void Mission4xRoad::begin(Ms now, uint32_t)
{
    stars_ = 0;
    asking_ = nudged_ = running_ = goal_ = lostSeen_ = broken_ = lapAfterFail_ = false;
    speed_ = laps_ = curves_ = goalRuns_ = fixes_ = lapSpeeds_ = failSpeeds_ = 0;
    firstFinishMs_ = 0;
    runStart_ = 0;
    lastProgress_ = now;
}

void Mission4xRoad::finish(MissionStep &out) const
{
    out.done = true;
    out.stars = stars_;
    out.evidence = (uint8_t)(EVIDENCE_BASE | (stars_ >= 3 ? EVIDENCE_BONUS : 0));
}

void Mission4xRoad::raise(MissionStep &out, uint8_t stars)
{
    if (stars <= stars_ || out.done)
        return;
    stars_ = stars;
    out.add(FeedbackKind::ROAD_STARS, stars_);
    if (stars_ >= 3)
        finish(out);
}

// 4.5 / 4.6 after any lap or counted lost run.
void Mission4xRoad::judgeSpeeds(MissionStep &out)
{
    if (!lapAfterFail_)
        return;
    raise(out, 1);
    if (id_ == MissionId::M4_5)
    {
        for (uint8_t s = 1; s < cfg::ROAD_SPEEDS; s++) // a lap at s, and s + 1 left the road
            if ((lapSpeeds_ & speedBit(s)) && (failSpeeds_ & speedBit((uint8_t)(s + 1))))
                raise(out, 3);
    }
    else if (countBits(lapSpeeds_) >= 2)
    {
        raise(out, 3);
    }
}

void Mission4xRoad::live(Ms now, const RoadState &road, MissionStep &out)
{
    if (!running_ || !road.following)
        return;
    if (road.curves > curves_)
        curves_ = road.curves;
    const int32_t turned = road.turnDeg < 0 ? -road.turnDeg : road.turnDeg;
    const uint8_t laps = (uint8_t)(turned / cfg::ROAD_LAP_DEG > 255 ? 255 : turned / cfg::ROAD_LAP_DEG);
    if (laps > laps_)
    {
        laps_ = laps;
        if (id_ == MissionId::M4_2 || id_ == MissionId::M4_5 || id_ == MissionId::M4_6)
        {
            lastProgress_ = now;
            out.add(FeedbackKind::ROAD_LAP, laps_);
        }
        if (id_ == MissionId::M4_2)
        {
            raise(out, laps_ >= cfg::ROAD_LAPS_BONUS ? 3 : 1);
        }
        else if ((id_ == MissionId::M4_5 || id_ == MissionId::M4_6) && laps_ == 1)
        {
            lapSpeeds_ |= speedBit(speed_);
            for (uint8_t s = (uint8_t)(speed_ + 1); s <= cfg::ROAD_SPEEDS; s++)
                if (failSpeeds_ & speedBit(s))
                    lapAfterFail_ = true;
            judgeSpeeds(out);
        }
    }
    if (id_ == MissionId::M4_1 && !goal_ && since(now, runStart_) >= cfg::ROAD_GOAL_MS)
    {
        goal_ = true;
        lastProgress_ = now;
        if (goalRuns_ < 255)
            goalRuns_++;
        out.add(FeedbackKind::ROAD_GOAL, (uint8_t)(cfg::ROAD_GOAL_MS / 1000));
        const bool had = stars_ != 0;
        if (lostSeen_)
            raise(out, 1); // the lost check came first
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
    const bool counted = e.followMs >= cfg::ROAD_MIN_MS;
    const uint8_t secs = (uint8_t)(e.followMs / 1000 > 255 ? 255 : e.followMs / 1000);
    const uint8_t before = stars_;
    bool progress = false;
    switch (id_)
    {
    case MissionId::M4_1:
        if (e.end == RoadEnd::LOST)
        {
            progress = !lostSeen_;
            lostSeen_ = true;
            out.add(FeedbackKind::ROAD_LOST, speed_);
            if (goalRuns_)
                raise(out, 1);
        }
        break;
    case MissionId::M4_3:
        if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            if (!stars_)
            {
                firstFinishMs_ = e.followMs;
                raise(out, 1);
            }
            else if ((uint64_t)e.followMs * 100u >= (uint64_t)firstFinishMs_ * cfg::ROAD_LONGER_PCT)
            {
                raise(out, 3);
            }
        }
        break;
    case MissionId::M4_4:
        if (e.end == RoadEnd::LOST && counted)
        {
            progress = !broken_;
            broken_ = true;
            out.add(FeedbackKind::ROAD_LOST, speed_);
        }
        else if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            if (broken_)
            {
                broken_ = false;
                if (fixes_ < 255)
                    fixes_++;
                if (!stars_)
                {
                    raise(out, 1);
                }
                else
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
            failSpeeds_ |= speedBit(speed_);
            out.add(FeedbackKind::ROAD_LOST, speed_);
            judgeSpeeds(out);
        }
        break;
    case MissionId::M4_7:
        if (e.end == RoadEnd::FINISH && counted)
        {
            progress = true;
            out.add(FeedbackKind::ROAD_FINISH, secs);
            raise(out, curves_ >= cfg::ROAD_CURVES_BONUS ? 3 : 1);
        }
        break;
    default: // M4_2: laps are judged while following
        break;
    }
    if (!progress && stars_ == before && !out.done && !(id_ == MissionId::M4_2 && laps_))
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
        goal_ = false;
        asking_ = false;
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
                raise(out, 3);
        }
        break;
    case RoadEvent::Kind::LEAVE:
        if (stars_)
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
