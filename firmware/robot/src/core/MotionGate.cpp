#include "MotionGate.h"

void MotionGate::begin(MotionSink *sink, uint32_t sessionIdleMs)
{
    sink_ = sink;
    sessionIdleMs_ = sessionIdleMs;
    owner_ = MotionOwner::NONE;
    reqLeft_ = reqRight_ = outLeft_ = outRight_ = 0;
    forwardBlocked_ = false;
    leaseActive_ = false;
    sessionId_ = 0;
    seqValid_ = false;
    remoteNeedsCentre_ = false;
}

void MotionGate::setOwner(MotionOwner owner, uint32_t now, bool stopMotion)
{
    if (owner == owner_)
        return;
    if (stopMotion)
        stop(StopReason::OWNER_CHANGED);
    else
    {
        reqLeft_ = reqRight_ = outLeft_ = outRight_ = 0;
        leaseActive_ = false;
    }

    remoteNeedsCentre_ = owner_ == MotionOwner::APP && owner == MotionOwner::REMOTE;
    owner_ = owner;
    if (owner == MotionOwner::APP)
    {
        if (++sessionCounter_ == 0)
            sessionCounter_ = 1; // 0 means "no session"
        sessionId_ = sessionCounter_;
        seqValid_ = false;
        sessionTouched_ = now;
    }
    else
        sessionId_ = 0;
}

bool MotionGate::acceptAppFrame(uint16_t sessionId, uint16_t seq, uint32_t now)
{
    if (owner_ != MotionOwner::APP || sessionId_ == 0 || sessionId != sessionId_)
        return false;
    if (seqValid_)
    {
        const uint16_t ahead = (uint16_t)(seq - lastSeq_);
        if (ahead < 1 || ahead > 32767)
            return false; // duplicate or older
    }
    seqValid_ = true;
    lastSeq_ = seq;
    sessionTouched_ = now;
    return true;
}

void MotionGate::output(int16_t left, int16_t right)
{
    sink_->setWheels(left, right);
    outLeft_ = left;
    outRight_ = right;
}

void MotionGate::applyRequest()
{
    int16_t left = reqLeft_, right = reqRight_;
    if (forwardBlocked_)
    {
        const int16_t fwd = (left + right) / 2;
        if (fwd > 0)
        {
            left -= fwd;
            right -= fwd;
        }
    }
    output(left, right);
}

bool MotionGate::drive(MotionSource source, int16_t left, int16_t right, uint32_t now, uint32_t leaseMs)
{
    if (!sink_)
        return false;
    const bool zero = left == 0 && right == 0;

    if (source == MotionSource::SAFETY)
    {
        reqLeft_ = reqRight_ = 0;
        leaseActive_ = false;
        output(left, right);
        return true;
    }

    const MotionOwner need = source == MotionSource::APP ? MotionOwner::APP : MotionOwner::REMOTE;
    if (owner_ != need)
        return false;
    if (source == MotionSource::REMOTE && remoteNeedsCentre_)
    {
        if (!zero)
            return false; // wait for a centred stick, then fresh input
        remoteNeedsCentre_ = false;
    }

    reqLeft_ = left;
    reqRight_ = right;
    leaseActive_ = !zero && leaseMs > 0;
    leaseDeadline_ = now + leaseMs;
    applyRequest();
    return true;
}

void MotionGate::setForwardBlocked(bool blocked)
{
    if (blocked == forwardBlocked_)
        return;
    forwardBlocked_ = blocked;
    if (sink_ && requested())
        applyRequest();
}

void MotionGate::stop(StopReason reason)
{
    (void)reason;
    if (sink_)
        sink_->stopWheels();
    reqLeft_ = reqRight_ = outLeft_ = outRight_ = 0;
    leaseActive_ = false;
}

StopReason MotionGate::update(uint32_t now)
{
    if (owner_ == MotionOwner::APP && sessionIdleMs_ > 0 && reached(now, sessionTouched_ + sessionIdleMs_))
    {
        stop(StopReason::SESSION_EXPIRED);
        owner_ = MotionOwner::NONE;
        sessionId_ = 0;
        return StopReason::SESSION_EXPIRED;
    }
    if (leaseActive_ && reached(now, leaseDeadline_))
    {
        stop(StopReason::LEASE_EXPIRED);
        return StopReason::LEASE_EXPIRED;
    }
    return StopReason::NONE;
}
