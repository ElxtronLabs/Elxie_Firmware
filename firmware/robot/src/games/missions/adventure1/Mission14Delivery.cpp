#include "Mission14Delivery.h"

#include "Adventure1Config.h"

namespace mission
{
namespace
{
bool still(const Observation &o) { return absOut(o.leftOut) <= cfg::REST_MAX_OUT && absOut(o.rightOut) <= cfg::REST_MAX_OUT; }
} // namespace

int32_t Mission14Delivery::distanceMm(int64_t outputMs)
{
    return (int32_t)(outputMs * cfg::DELIVERY_FULL_SPEED_MM_S / (255 * 1000));
}

void Mission14Delivery::begin(Ms now, uint32_t, uint16_t)
{
    head_ = count_ = 0;
    inDrive_ = false;
    acc_ = 0;
    cue_ = Cue::WAITING;
    paused_ = pausedSoft_ = false;
    cueAt_ = pausedAt_ = now;
    stretchMm_ = 0;
    lastT_ = now;
    stillSince_ = now;
    lastProgress_ = now;
    hintLevel_ = 0;
}

void Mission14Delivery::push(Ms now, int16_t avg)
{
    ring_[head_] = {now, avg};
    head_ = (uint8_t)((head_ + 1) % RING);
    if (count_ < RING)
        count_++;
}

// Gentle: from 80 % of the cruise level to rest no faster than the limit. Only samples in the
// cruise window before the first sample at rest are looked at.
bool Mission14Delivery::gentle(Ms restStart) const
{
    int16_t cruise = 0;
    for (uint8_t i = 0; i < count_; i++)
        if (inWindow(ring_[i], restStart) && ring_[i].avg > cruise)
            cruise = ring_[i].avg;
    if (cruise <= 0)
        return false;
    const int32_t level = cruise * 4 / 5;
    Ms lastHigh = 0; // the cruise sample itself is at or above the level, so one always exists
    for (uint8_t i = 0; i < count_; i++)
        if (inWindow(ring_[i], restStart) && ring_[i].avg >= level && (int32_t)(ring_[i].t - lastHigh) > 0)
            lastHigh = ring_[i].t;
    const uint32_t rampMs = since(restStart, lastHigh); // last high sample -> first sample at rest
    return (int64_t)level * 1000 <= (int64_t)cfg::DELIVERY_GENTLE_MAX_DECEL * rampMs;
}

bool Mission14Delivery::inWindow(const Sample &s, Ms restStart)
{
    return (int32_t)(restStart - s.t) > 0 && since(restStart, s.t) <= cfg::DELIVERY_CRUISE_WINDOW_MS;
}

void Mission14Delivery::judge(int32_t mm, bool soft, bool cueStop, MissionStep &out)
{
    if (mm < cfg::DELIVERY_TARGET_MM - cfg::DELIVERY_TOLERANCE_MM)
        out.add(FeedbackKind::DELIVERY_SHORT);
    else if (mm > cfg::DELIVERY_TARGET_MM + cfg::DELIVERY_TOLERANCE_MM)
        out.add(FeedbackKind::DELIVERY_LONG);
    else
    {
        out.add(FeedbackKind::DELIVERY_OK, soft ? 1 : 0);
        out.done = true;
        out.evidence = (uint8_t)(EVIDENCE_BASE | (cueStop ? EVIDENCE_CUE : 0) | (soft ? EVIDENCE_GENTLE : 0));
    }
}

void Mission14Delivery::stopped(Ms now, MissionStep &out)
{
    const int32_t mm = travelMm();
    const int32_t low = cfg::DELIVERY_TARGET_MM - cfg::DELIVERY_TOLERANCE_MM;
    const int32_t high = cfg::DELIVERY_TARGET_MM + cfg::DELIVERY_TOLERANCE_MM;
    if (mm < cfg::DELIVERY_MIN_DRIVE_MM)
        return; // a tap
    progress(now);
    const bool soft = gentle(stillSince_);
    if (cue_ == Cue::OPEN && since(stillSince_, cueAt_) <= cfg::DELIVERY_CUE_RESPONSE_MS && mm <= high)
    {
        cue_ = Cue::STOPPED;
        paused_ = true;
        pausedSoft_ = soft;
        pausedAt_ = now;
        out.add(FeedbackKind::DELIVERY_CUE_STOP);
        return;
    }
    const int32_t stretch = mm > stretchMm_ ? mm - stretchMm_ : stretchMm_ - mm;
    if (cue_ == Cue::STOPPED && mm < low && stretch < cfg::DELIVERY_MIN_DRIVE_MM)
    {
        paused_ = true; // only a tap since the cue stop: still waiting there
        return;
    }
    judge(mm, soft, cue_ == Cue::STOPPED, out);
}

MissionStep Mission14Delivery::step(Ms now, const Observation &obs)
{
    MissionStep out;
    uint32_t dt = since(now, lastT_);
    lastT_ = now;
    if (dt > cfg::YAW_MAX_DT_MS)
        dt = cfg::YAW_MAX_DT_MS; // a long gap in the loop must not invent distance
    const int16_t avg = (int16_t)(((int)obs.leftOut + (int)obs.rightOut) / 2);
    const bool rest = still(obs);
    if (!rest && !inDrive_)
    {
        inDrive_ = true;
        head_ = count_ = 0; // slowing down is judged on this stretch only
        if (!paused_)
        {
            acc_ = 0;
            cue_ = Cue::WAITING;
        }
        paused_ = false;
        stretchMm_ = travelMm();
        progress(now);
    }
    push(now, avg);

    if (!rest)
    {
        stillSince_ = 0;
        acc_ += (int64_t)avg * dt;
        if (cue_ == Cue::WAITING && avg > 0 && travelMm() >= cfg::DELIVERY_CUE_MM)
        {
            cue_ = Cue::OPEN;
            cueAt_ = now;
            out.add(FeedbackKind::DELIVERY_CUE);
        }
    }
    else
    {
        if (!stillSince_)
            stillSince_ = now;
        if (inDrive_ && since(now, stillSince_) >= cfg::STOP_HOLD_MS)
        {
            inDrive_ = false;
            stopped(now, out);
        }
        else if (paused_ && travelMm() >= cfg::DELIVERY_TARGET_MM - cfg::DELIVERY_TOLERANCE_MM &&
                 since(now, pausedAt_) >= cfg::DELIVERY_CUE_RESUME_MS)
        {
            paused_ = false; // already at the destination and staying there
            judge(travelMm(), pausedSoft_, false, out);
        }
        if (out.done)
            return out;
    }

    // Strip cue from the estimate of this drive: green that flashes faster towards the window,
    // fastest inside it, yellow past it. The finished delivery lights solid green (host).
    {
        const int32_t mm = travelMm();
        const int32_t low = cfg::DELIVERY_TARGET_MM - cfg::DELIVERY_TOLERANCE_MM;
        uint8_t cue;
        if (mm > cfg::DELIVERY_TARGET_MM + cfg::DELIVERY_TOLERANCE_MM)
            cue = LIGHT_YELLOW;
        else if (mm >= low)
            cue = LIGHT_FLASH_MAX;
        else
            cue = (uint8_t)(mm * LIGHT_FLASH_MAX / low);
        out.add(FeedbackKind::DRIVE_LIGHT, cue);
    }

    if (hintLevel_ == 0 && since(now, lastProgress_) >= cfg::HINT_NUDGE_MS)
    {
        hintLevel_ = 1;
        out.add(FeedbackKind::HINT_NUDGE, HINT_DELIVER);
    }
    else if (hintLevel_ == 1 && since(now, lastProgress_) >= cfg::HINT_EXAMPLE_MS)
    {
        hintLevel_ = 2;
        out.add(FeedbackKind::HINT_EXAMPLE, HINT_DELIVER);
    }
    return out;
}
} // namespace mission
