// Ownership and Free Ride rules (contracts/product/FREE_RIDE.md §3, §4, §6).
#include <cstdio>
#include "OwnerState.h"
#include "FreeRideRules.h"

using namespace product;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void owner()
{
    OwnerState o;
    CHECK(o.owner() == InputSource::NONE);
    // an app connecting alone owns nothing
    CHECK(!o.update(true, false));
    CHECK(o.owner() == InputSource::NONE);
    // remote connects: it is the owner, the app stays a viewer
    CHECK(o.update(true, true));
    CHECK(o.owner() == InputSource::ESP_NOW);
    // app takes control explicitly; the remote is inactive
    CHECK(o.grantApp());
    CHECK(o.owner() == InputSource::BLE);
    // remote link dropping or coming back does not change an app owner
    CHECK(!o.update(true, false));
    CHECK(!o.update(true, true));
    CHECK(o.owner() == InputSource::BLE);
    // release: back to the remote
    CHECK(o.revokeApp());
    CHECK(o.owner() == InputSource::ESP_NOW);
    CHECK(!o.revokeApp());
    // the app cannot take control without a link
    OwnerState p;
    p.update(false, true);
    CHECK(!p.grantApp());
    CHECK(p.owner() == InputSource::ESP_NOW);
    // app owns, remote absent, then the app link drops: nobody owns, and the flag is reported once
    OwnerState q;
    q.update(true, false);
    CHECK(q.grantApp());
    CHECK(q.owner() == InputSource::BLE);
    CHECK(q.update(false, false));
    CHECK(q.owner() == InputSource::NONE);
    CHECK(q.takeAppLinkLost());
    CHECK(!q.takeAppLinkLost());
    // app owns, app link drops while the remote is connected: the remote gets control back
    OwnerState r;
    r.update(true, true);
    r.grantApp();
    CHECK(r.update(false, true));
    CHECK(r.owner() == InputSource::ESP_NOW);
    // reconnecting does not give the app control again
    CHECK(!r.update(true, true));
    CHECK(r.owner() == InputSource::ESP_NOW);
    CHECK(!r.appHoldsControl());
    // an app connect or disconnect never touches a remote owner
    OwnerState s;
    s.update(false, true);
    CHECK(!s.update(true, true));
    CHECK(!s.update(false, true));
    CHECK(s.owner() == InputSource::ESP_NOW);
    // remote link lost while it owns: nobody
    CHECK(s.update(false, false));
    CHECK(s.owner() == InputSource::NONE);
}

static Facts F(Activity a, Owner o, Starter s) { Facts f; f.activity = a; f.owner = o; f.starter = s; return f; }

static void rules()
{
    for (Activity a : {Activity::IDLE, Activity::FREE_RIDE})
        CHECK(checkStartFreeRide(F(a, Owner::REMOTE, Starter::NONE)) == Err::OK);
    for (Activity a : {Activity::GAME, Activity::BLOCKS, Activity::PAIRING})
        CHECK(checkStartFreeRide(F(a, Owner::REMOTE, Starter::NONE)) == Err::BUSY);

    // stop: only the starter, and not while the app owns control
    CHECK(checkStopFreeRide(F(Activity::IDLE, Owner::NONE, Starter::NONE)) == Err::OK);
    CHECK(checkStopFreeRide(F(Activity::FREE_RIDE, Owner::REMOTE, Starter::APP)) == Err::OK);
    CHECK(checkStopFreeRide(F(Activity::FREE_RIDE, Owner::NONE, Starter::APP)) == Err::OK);
    CHECK(checkStopFreeRide(F(Activity::FREE_RIDE, Owner::REMOTE, Starter::REMOTE)) == Err::CONTROL_DENIED);
    CHECK(checkStopFreeRide(F(Activity::FREE_RIDE, Owner::APP, Starter::APP)) == Err::INVALID_STATE);
    CHECK(checkStopFreeRide(F(Activity::FREE_RIDE, Owner::APP, Starter::REMOTE)) == Err::INVALID_STATE);
    CHECK(checkStopFreeRide(F(Activity::BLOCKS, Owner::REMOTE, Starter::NONE)) == Err::INVALID_STATE);

    // acquire needs Free Ride; busy activities are BUSY
    CHECK(checkAcquire(F(Activity::FREE_RIDE, Owner::REMOTE, Starter::REMOTE)) == Err::OK);
    CHECK(checkAcquire(F(Activity::FREE_RIDE, Owner::APP, Starter::APP)) == Err::OK);
    CHECK(checkAcquire(F(Activity::IDLE, Owner::REMOTE, Starter::NONE)) == Err::INVALID_STATE);
    for (Activity a : {Activity::GAME, Activity::BLOCKS, Activity::PAIRING})
        CHECK(checkAcquire(F(a, Owner::REMOTE, Starter::NONE)) == Err::BUSY);

    CHECK(checkRelease(F(Activity::FREE_RIDE, Owner::APP, Starter::APP), true) == Err::OK);
    CHECK(checkRelease(F(Activity::FREE_RIDE, Owner::APP, Starter::APP), false) == Err::SESSION_EXPIRED);
    CHECK(checkRelease(F(Activity::FREE_RIDE, Owner::REMOTE, Starter::APP), true) == Err::INVALID_STATE);

    CHECK(checkFeedback(F(Activity::FREE_RIDE, Owner::APP, Starter::APP)) == Err::OK);
    CHECK(checkFeedback(F(Activity::FREE_RIDE, Owner::REMOTE, Starter::APP)) == Err::CONTROL_DENIED);
    CHECK(checkFeedback(F(Activity::IDLE, Owner::APP, Starter::NONE)) == Err::INVALID_STATE);

    // when the owner changes
    CHECK(!endsFreeRideOnOwnerChange(Owner::REMOTE, Owner::APP, Starter::REMOTE)); // app takes over
    CHECK(!endsFreeRideOnOwnerChange(Owner::NONE, Owner::APP, Starter::APP));
    CHECK(endsFreeRideOnOwnerChange(Owner::APP, Owner::REMOTE, Starter::APP));     // release: idle
    CHECK(endsFreeRideOnOwnerChange(Owner::APP, Owner::NONE, Starter::REMOTE));    // app gone: idle
    CHECK(endsFreeRideOnOwnerChange(Owner::REMOTE, Owner::NONE, Starter::REMOTE)); // remote lost
    CHECK(!endsFreeRideOnOwnerChange(Owner::REMOTE, Owner::NONE, Starter::APP));   // app's ride survives
    CHECK(!endsFreeRideOnOwnerChange(Owner::NONE, Owner::REMOTE, Starter::APP));
}

int main()
{
    owner();
    rules();
    if (fails)
    {
        printf("%d check(s) failed\n", fails);
        return 1;
    }
    printf("control tests passed\n");
    return 0;
}
