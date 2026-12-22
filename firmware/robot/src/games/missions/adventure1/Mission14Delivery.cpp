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

void Mission14Delivery::begin(Ms now, uint32_t)
{
    head_ = count_ = 0;
    inDrive_ = false;
    acc_ = 0;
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

MissionStep Mission14Delivery::step(Ms now, const Observation &obs)
{
    MissionStep out;
    uint32_t dt = since(now, lastT_);
    lastT_ = now;
    if (dt > cfg::YAW_MAX_DT_MS)
        dt = cfg::YAW_MAX_DT_MS; // a long gap in the loop must not invent distance
    const int16_t avg = (int16_t)(((int)obs.leftOut + (int)obs.rightOut) / 2);
    const bool rest = still(obs);
    push(now, avg);

    if (!rest)
    {
        if (!inDrive_)
        {
            inDrive_ = true;
            acc_ = 0;
            progress(now);
        }
        stillSince_ = 0;
        acc_ += (int64_t)avg * dt;
    }
    else
    {
        if (!stillSince_)
            stillSince_ = now;
        if (inDrive_ && since(now, stillSince_) >= cfg::STOP_HOLD_MS)
        {
            inDrive_ = false;
            const int32_t mm = acc_ > 0 ? distanceMm(acc_) : 0;
            if (mm >= cfg::DELIVERY_MIN_DRIVE_MM)
            {
                progress(now);
                if (mm < cfg::DELIVERY_TARGET_MM - cfg::DELIVERY_TOLERANCE_MM)
                    out.add(FeedbackKind::DELIVERY_SHORT);
                else if (mm > cfg::DELIVERY_TARGET_MM + cfg::DELIVERY_TOLERANCE_MM)
                    out.add(FeedbackKind::DELIVERY_LONG);
                else
                {
                    const bool soft = gentle(stillSince_);
                    out.add(FeedbackKind::DELIVERY_OK, soft ? 1 : 0);
                    out.done = true;
                    out.stars = soft ? 3 : 1;
                    out.evidence = (uint8_t)(EVIDENCE_BASE | (soft ? EVIDENCE_GENTLE : 0));
                    return out;
                }
            }
        }
    }

    // Strip cue from the estimate of this drive: green that flashes faster towards the window,
    // fastest inside it, yellow past it. The finished delivery lights solid green (host).
    {
        const int32_t mm = acc_ > 0 ? distanceMm(acc_) : 0;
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
