#ifndef MOTION_GATE_H
#define MOTION_GATE_H

#include <stdint.h>

// The one path for manual motion (Free Ride) to the wheels: who may drive, for how long,
// and the immediate stop. Pure logic (no Arduino, time is passed in) so it runs in host tests.
// Blocks drives the motors itself and is outside this gate (see contracts/product/FREE_RIDE.md §11).

class MotionSink
{
public:
    virtual ~MotionSink() = default;
    virtual void setWheels(int16_t left, int16_t right) = 0; // -255..255
    virtual void stopWheels() = 0;
};

enum class MotionOwner : uint8_t
{
    NONE = 0,
    REMOTE,
    APP
};

enum class MotionSource : uint8_t
{
    REMOTE,
    APP,
    SAFETY // the robot's own manoeuvre (obstacle back-off): allowed whoever the owner is
};

enum class StopReason : uint8_t
{
    NONE = 0, // returned by update() when nothing expired
    STOP,
    OWNER_CHANGED,
    LEASE_EXPIRED,
    SESSION_EXPIRED
};

class MotionGate
{
public:
    void begin(MotionSink *sink, uint32_t sessionIdleMs);

    // Ownership. Changing the owner stops motion (unless stopMotion is false: Blocks mode).
    // Becoming APP starts a new session; leaving APP for REMOTE makes the remote show a
    // centred stick and then fresh input before it can drive. Setting the same owner is a no-op.
    void setOwner(MotionOwner owner, uint32_t now, bool stopMotion = true);
    void requireRemoteCentre() { remoteNeedsCentre_ = true; }
    MotionOwner owner() const { return owner_; }
    uint16_t sessionId() const { return sessionId_; } // 0 = no app session

    // App drive frames (contract §5): current session, sequence newer by 1..32767 (mod 65536);
    // the first frame of a session may have any sequence. A valid frame renews the session.
    bool acceptAppFrame(uint16_t sessionId, uint16_t seq, uint32_t now);

    // Wheel request (-255..255) from the owner, or a SAFETY manoeuvre. The request stays valid for
    // leaseMs (0 = no expiry) and is renewed by the next request; it is what the lease watches,
    // even while forward driving is blocked. A zero request releases the wheels. SAFETY output
    // replaces any request. True if accepted.
    bool drive(MotionSource source, int16_t left, int16_t right, uint32_t now, uint32_t leaseMs);

    // Obstacle ahead: the forward part of the request is removed (reversing and turning on the
    // spot still work). Applies to the current and later requests.
    void setForwardBlocked(bool blocked);

    void stop(StopReason reason = StopReason::STOP); // immediate hard stop, any owner
    bool moving() const { return outLeft_ != 0 || outRight_ != 0; }
    bool requested() const { return reqLeft_ != 0 || reqRight_ != 0; }
    int16_t leftOut() const { return outLeft_; }
    int16_t rightOut() const { return outRight_; }

    // Every loop pass. Stops and returns LEASE_EXPIRED or SESSION_EXPIRED when one ran out.
    // A session that expires leaves the owner NONE: the caller hands control back.
    StopReason update(uint32_t now);

private:
    static bool reached(uint32_t now, uint32_t deadline) { return (int32_t)(now - deadline) >= 0; }
    void output(int16_t left, int16_t right);
    void applyRequest();

    MotionSink *sink_ = nullptr;
    uint32_t sessionIdleMs_ = 0;

    MotionOwner owner_ = MotionOwner::NONE;
    int16_t reqLeft_ = 0, reqRight_ = 0; // what the owner asked for
    int16_t outLeft_ = 0, outRight_ = 0; // what went to the wheels
    bool forwardBlocked_ = false;
    bool leaseActive_ = false;
    uint32_t leaseDeadline_ = 0;

    uint16_t sessionId_ = 0;
    uint16_t sessionCounter_ = 0;
    bool seqValid_ = false;
    uint16_t lastSeq_ = 0;
    uint32_t sessionTouched_ = 0;

    bool remoteNeedsCentre_ = false;
};

#endif // MOTION_GATE_H
