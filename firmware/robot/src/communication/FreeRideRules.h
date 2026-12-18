#ifndef FREE_RIDE_RULES_H
#define FREE_RIDE_RULES_H

#include "ProductProtocol.h"

// Which Free Ride and control requests are allowed, as decided by contracts/product/FREE_RIDE.md
// §3, §4 and §6. Pure functions of the current facts (no Arduino), tested on the host.

namespace product
{
enum class Starter : uint8_t { NONE, REMOTE, APP }; // who started the running Free Ride

struct Facts
{
    Activity activity = Activity::IDLE;
    Owner owner = Owner::NONE;
    Starter starter = Starter::NONE;
};

// Free Ride may start from idle; asking again while it runs is fine. Games, Blocks and pairing are busy.
inline Err checkStartFreeRide(const Facts &f)
{
    return (f.activity == Activity::IDLE || f.activity == Activity::FREE_RIDE) ? Err::OK : Err::BUSY;
}

// The app stops a Free Ride only if it started it and does not own control (it uses release then).
inline Err checkStopFreeRide(const Facts &f)
{
    if (f.activity == Activity::IDLE)
        return Err::OK; // already stopped
    if (f.activity != Activity::FREE_RIDE || f.owner == Owner::APP)
        return Err::INVALID_STATE;
    return f.starter == Starter::APP ? Err::OK : Err::CONTROL_DENIED;
}

inline Err checkAcquire(const Facts &f)
{
    if (f.activity == Activity::GAME || f.activity == Activity::BLOCKS || f.activity == Activity::PAIRING)
        return Err::BUSY;
    return f.activity == Activity::FREE_RIDE ? Err::OK : Err::INVALID_STATE;
}

inline Err checkRelease(const Facts &f, bool sessionMatches)
{
    if (f.owner != Owner::APP)
        return Err::INVALID_STATE;
    return sessionMatches ? Err::OK : Err::SESSION_EXPIRED;
}

// Honk and LED colour: only the app that owns control, and only in Free Ride.
inline Err checkFeedback(const Facts &f)
{
    if (f.activity != Activity::FREE_RIDE)
        return Err::INVALID_STATE;
    return f.owner == Owner::APP ? Err::OK : Err::CONTROL_DENIED;
}

// A Free Ride that the remote started ends when the remote's control ends; one the app started
// survives the remote coming and going. Losing app control always ends the activity (A-3).
inline bool endsFreeRideOnOwnerChange(Owner previous, Owner now, Starter starter)
{
    if (now == Owner::APP)
        return false; // the app takes over the running activity
    if (previous == Owner::APP)
        return true;
    return starter != Starter::APP;
}
} // namespace product

#endif // FREE_RIDE_RULES_H
