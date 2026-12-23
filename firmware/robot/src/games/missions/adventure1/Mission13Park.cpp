#include "Mission13Park.h"

#include "Adventure1Config.h"

namespace mission
{
uint8_t Mission13Park::obstacleStopCm() const { return cfg::PARK_STOP_CM; }
uint8_t Mission13Park::obstacleClearCm() const { return cfg::PARK_CLEAR_CM; }

void Mission13Park::begin(Ms now, uint32_t, uint16_t)
{
    stage_ = Stage::FIRST;
    parks_ = 0;
    drove_ = spoiled_ = closeSaid_ = false;
    fwdSince_ = holdSince_ = awaySince_ = closeSince_ = deadline_ = 0;
    pushing_ = pushNear_ = crept_ = false;
    pushSince_ = restSince_ = 0;
    pushes_ = 0;
    lastCm_ = 0;
    lastValid_ = now;
    lastProgress_ = now;
    hintLevel_ = 0;
}

void Mission13Park::trackPush(Ms now, bool fwd, bool rest)
{
    if (!rest)
        restSince_ = 0;
    else if (!restSince_)
        restSince_ = now;
    if (rest && since(now, restSince_) >= cfg::PARK_PUSH_RELEASE_MS)
        pushing_ = false;
    if (!fwd)
        return;
    if (!pushing_)
    {
        pushing_ = true;
        pushSince_ = now;
        pushNear_ = lastCm_ > cfg::PARK_FAR_CM && lastCm_ <= cfg::PARK_CREEP_NEAR_CM &&
                    since(now, lastValid_) <= cfg::PARK_DROPOUT_MS;
    }
    else if (pushNear_ && since(now, pushSince_) >= cfg::PARK_PUSH_MIN_MS)
    {
        pushNear_ = false;
        if (pushes_ < cfg::PARK_CREEP_PUSHES)
            pushes_++;
        if (pushes_ >= cfg::PARK_CREEP_PUSHES)
            drove_ = true; // short pushes add up to driving in
        progress(now);
    }
}

MissionStep Mission13Park::step(Ms now, const Observation &obs)
{
    MissionStep out;
    const Motion m = classifyMotion(obs.leftOut, obs.rightOut);
    const bool fwd = m == Motion::FORWARD;
    const bool rest = m == Motion::REST;
    const bool valid = obs.distanceCm > 0;
    const int d = obs.distanceCm;
    if (valid)
    {
        lastValid_ = now;
        lastCm_ = obs.distanceCm;
    }
    trackPush(now, fwd, rest);

    if (fwd)
    {
        if (!fwdSince_)
            fwdSince_ = now;
        if (!drove_ && since(now, fwdSince_) >= cfg::ACTION_HOLD_MS)
        {
            drove_ = true;
            progress(now);
        }
    }
    else
        fwdSince_ = 0;

    // Out of the garage: the next park starts fresh (and a bump is forgiven).
    if (valid && d >= cfg::PARK_LEAVE_CM)
    {
        if (!awaySince_)
            awaySince_ = now;
        if (since(now, awaySince_) >= cfg::PARK_LEAVE_HOLD_MS)
        {
            if (drove_ || spoiled_)
                progress(now);
            if (spoiled_ || stage_ == Stage::WAIT_LEAVE || d > cfg::PARK_CREEP_NEAR_CM)
                pushes_ = 0; // a new approach
            drove_ = spoiled_ = false;
            holdSince_ = 0;
            if (stage_ == Stage::WAIT_LEAVE)
            {
                stage_ = Stage::WAIT_SECOND;
                deadline_ = now + cfg::PARK_SECOND_WAIT_MS;
            }
        }
    }
    else if (valid)
        awaySince_ = 0;

    // Bump: forward driving into a near wall, past the start-up jolt.
    if (obs.bump && fwdSince_ && since(now, fwdSince_) >= cfg::PARK_BUMP_SETTLE_MS &&
        (!valid || d <= cfg::PARK_BUMP_NEAR_CM) && stage_ != Stage::WAIT_LEAVE && !spoiled_)
    {
        spoiled_ = true;
        holdSince_ = 0;
        progress(now);
        out.add(FeedbackKind::PARK_BUMP);
    }

    if (stage_ != Stage::WAIT_LEAVE)
    {
        const bool inZone = valid && d >= cfg::PARK_NEAR_CM && d <= cfg::PARK_FAR_CM;
        if (drove_ && !spoiled_ && rest && inZone)
        {
            if (!holdSince_)
                holdSince_ = now;
        }
        else if (!(holdSince_ && drove_ && !spoiled_ && rest && !valid && since(now, lastValid_) <= cfg::PARK_DROPOUT_MS))
            holdSince_ = 0;

        if (holdSince_ && valid && since(now, holdSince_) >= cfg::PARK_HOLD_MS) // finished by a fresh reading, never by silence
        {
            parks_++;
            crept_ = crept_ || pushes_ >= cfg::PARK_CREEP_PUSHES;
            holdSince_ = 0;
            progress(now);
            out.add(FeedbackKind::PARK_OK, parks_);
            if (parks_ >= 2)
            {
                out.done = true;
                out.evidence = (uint8_t)(EVIDENCE_BASE | (crept_ ? EVIDENCE_CREEP : 0) | EVIDENCE_TWICE);
                return out;
            }
            stage_ = Stage::WAIT_LEAVE;
            deadline_ = now + cfg::PARK_LEAVE_WAIT_MS;
        }
    }

    // Strip cue (the host flashes it): yellow past the zone, solid green once this park is counted
    // and the robot is still in the zone, otherwise green that flashes faster the nearer the zone.
    if (valid)
    {
        uint8_t cue;
        if (d < cfg::PARK_NEAR_CM)
            cue = LIGHT_YELLOW;
        else if (stage_ == Stage::WAIT_LEAVE && d <= cfg::PARK_FAR_CM)
            cue = LIGHT_SOLID;
        else if (d <= cfg::PARK_FAR_CM)
            cue = LIGHT_FLASH_MAX;
        else if (d >= cfg::PARK_FLASH_FAR_CM)
            cue = 0;
        else
            cue = (uint8_t)((cfg::PARK_FLASH_FAR_CM - d) * LIGHT_FLASH_MAX / (cfg::PARK_FLASH_FAR_CM - cfg::PARK_FAR_CM));
        out.add(FeedbackKind::DRIVE_LIGHT, cue);
    }
    else if (since(now, lastValid_) > cfg::PARK_DROPOUT_MS) // a short missing echo keeps the last cue
        out.add(FeedbackKind::DRIVE_LIGHT, 0);

    if (stage_ == Stage::FIRST)
    {
        // stopped nearer than the zone: ask once to back up a little
        if (drove_ && rest && valid && d < cfg::PARK_NEAR_CM)
        {
            if (!closeSince_)
                closeSince_ = now;
            if (!closeSaid_ && since(now, closeSince_) >= cfg::PARK_TOO_CLOSE_MS)
            {
                closeSaid_ = true;
                out.add(FeedbackKind::HINT_NUDGE, HINT_BACK_UP);
            }
        }
        else
            closeSince_ = 0, closeSaid_ = false;

        if (hintLevel_ == 0 && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
        {
            hintLevel_ = 1;
            out.add(FeedbackKind::HINT_NUDGE, HINT_DRIVE_IN);
        }
        else if (hintLevel_ == 1 && since(now, lastProgress_) >= cfg::HINT_EXAMPLE_MS)
        {
            hintLevel_ = 2;
            out.add(FeedbackKind::HINT_EXAMPLE, HINT_DRIVE_IN);
        }
    }
    else if ((int32_t)(now - deadline_) >= 0) // the bonus window closed: the first park stands
    {
        out.done = true;
        out.evidence = (uint8_t)(EVIDENCE_BASE | (crept_ ? EVIDENCE_CREEP : 0));
    }
    return out;
}
} // namespace mission
