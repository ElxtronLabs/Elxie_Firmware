// Host tests for MotionGate (ownership, lease, session, sequence, handoff). No hardware.
#include "MotionGate.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct FakeSink : MotionSink
{
    int16_t l = 0, r = 0;
    int stops = 0, sets = 0;
    void setWheels(int16_t a, int16_t b) override { l = a; r = b; sets++; }
    void stopWheels() override { l = r = 0; stops++; }
};

static const uint32_t REMOTE_LEASE = 300, IDLE = 10000;

struct Rig
{
    FakeSink sink;
    MotionGate g;
    Rig(MotionOwner o = MotionOwner::REMOTE) { g.begin(&sink, IDLE); g.setOwner(o, 0); sink.stops = 0; sink.sets = 0; }
};

static void lease_expires()
{
    Rig t;
    CHECK(t.g.drive(MotionSource::REMOTE, 100, 100, 1000, REMOTE_LEASE));
    CHECK(t.sink.l == 100 && t.sink.r == 100);
    CHECK(t.g.update(1299) == StopReason::NONE && t.g.moving());
    CHECK(t.g.update(1300) == StopReason::LEASE_EXPIRED);
    CHECK(!t.g.moving() && t.sink.l == 0 && t.sink.r == 0);
    CHECK(t.g.update(5000) == StopReason::NONE); // reported once
}

static void lease_renewed_by_next_request()
{
    Rig t;
    t.g.drive(MotionSource::REMOTE, 80, 80, 0, REMOTE_LEASE);
    t.g.drive(MotionSource::REMOTE, 90, 90, 200, REMOTE_LEASE); // renews to 500
    CHECK(t.g.update(499) == StopReason::NONE);
    CHECK(t.g.update(500) == StopReason::LEASE_EXPIRED);
}

static void no_lease_when_zero_ms()
{
    Rig t;
    t.g.drive(MotionSource::REMOTE, 100, 100, 0, 0);
    CHECK(t.g.update(1000000) == StopReason::NONE && t.g.moving());
}

static void zero_drive_stops_and_clears_lease()
{
    Rig t;
    t.g.drive(MotionSource::REMOTE, 100, 100, 0, REMOTE_LEASE);
    CHECK(t.g.drive(MotionSource::REMOTE, 0, 0, 10, REMOTE_LEASE));
    CHECK(!t.g.moving() && !t.g.requested() && t.sink.sets == 2); // wheels released, driver stays enabled
    CHECK(t.g.update(400) == StopReason::NONE);
}

static void blocked_removes_forward_keeps_turn()
{
    Rig t;
    t.g.setForwardBlocked(true);
    t.g.drive(MotionSource::REMOTE, 150, 150, 0, REMOTE_LEASE); // straight ahead: nothing left
    CHECK(!t.g.moving() && t.g.requested());
    t.g.drive(MotionSource::REMOTE, -100, -100, 10, REMOTE_LEASE); // reversing works
    CHECK(t.sink.l == -100 && t.sink.r == -100);
    t.g.drive(MotionSource::REMOTE, 200, -200, 20, REMOTE_LEASE); // spin on the spot works
    CHECK(t.sink.l == 200 && t.sink.r == -200);
    t.g.drive(MotionSource::REMOTE, 200, 100, 30, REMOTE_LEASE); // arc: the forward part (150) goes
    CHECK(t.sink.l == 50 && t.sink.r == -50);
}

static void unblocking_applies_the_standing_request()
{
    Rig t;
    t.g.setForwardBlocked(true);
    t.g.drive(MotionSource::REMOTE, 150, 150, 0, REMOTE_LEASE);
    CHECK(!t.g.moving());
    t.g.setForwardBlocked(false);
    CHECK(t.sink.l == 150 && t.sink.r == 150);
    t.g.setForwardBlocked(true);
    CHECK(!t.g.moving() && t.g.requested());
}

static void stale_request_expires_even_while_blocked()
{
    Rig t;
    t.g.setForwardBlocked(true);
    t.g.drive(MotionSource::REMOTE, 150, 150, 0, REMOTE_LEASE); // output is zero, the request stands
    CHECK(t.g.update(300) == StopReason::LEASE_EXPIRED);        // no input for 300 ms: forgotten
    CHECK(!t.g.requested());
    t.g.setForwardBlocked(false);                                // the obstacle goes: nothing launches
    CHECK(!t.g.moving() && t.sink.l == 0);
}

static void blocked_does_not_move_a_parked_robot()
{
    Rig t;
    const int sets = t.sink.sets;
    t.g.setForwardBlocked(true);
    t.g.setForwardBlocked(false);
    CHECK(t.sink.sets == sets);
}

static void lease_survives_clock_wrap()
{
    Rig t;
    const uint32_t t0 = 0xFFFFFF00u;
    t.g.drive(MotionSource::REMOTE, 100, 100, t0, REMOTE_LEASE);
    CHECK(t.g.update(t0 + 200) == StopReason::NONE);   // before wrap
    CHECK(t.g.update(t0 + 299) == StopReason::NONE);   // wrapped past 0
    CHECK(t.g.update(t0 + 300) == StopReason::LEASE_EXPIRED);
}

static void non_owner_cannot_drive()
{
    Rig t(MotionOwner::REMOTE);
    CHECK(!t.g.drive(MotionSource::APP, 100, 100, 0, 300));
    CHECK(t.sink.sets == 0 && !t.g.moving());
    Rig none(MotionOwner::NONE);
    CHECK(!none.g.drive(MotionSource::REMOTE, 100, 100, 0, 300));
}

static void stop_overrides_any_owner()
{
    Rig t(MotionOwner::APP);
    t.g.drive(MotionSource::APP, 100, 100, 0, 300);
    t.g.stop();
    CHECK(!t.g.moving() && t.sink.l == 0);
    CHECK(t.g.owner() == MotionOwner::APP); // stop keeps the session
}

static void safety_drive_ignores_owner_and_lease()
{
    Rig t(MotionOwner::REMOTE);
    t.g.drive(MotionSource::REMOTE, 100, 100, 0, 300);
    CHECK(t.g.drive(MotionSource::SAFETY, -150, -150, 50, 0));
    CHECK(t.sink.l == -150);
    CHECK(!t.g.requested());                                       // the back-off replaced the request
    CHECK(t.g.update(100000) == StopReason::NONE && t.g.moving()); // the caller ends the back-off
    t.g.setForwardBlocked(true);
    CHECK(t.sink.l == -150);                                       // blocking does not disturb it
    Rig none(MotionOwner::NONE);
    CHECK(none.g.drive(MotionSource::SAFETY, -150, -150, 0, 0));
}

static void app_takes_control_from_remote()
{
    Rig t(MotionOwner::REMOTE);
    t.g.drive(MotionSource::REMOTE, 120, 120, 0, 300);
    t.g.setOwner(MotionOwner::APP, 100);
    CHECK(!t.g.moving() && t.sink.stops == 1);   // current motion stops
    CHECK(t.g.owner() == MotionOwner::APP && t.g.sessionId() != 0);
    CHECK(!t.g.drive(MotionSource::REMOTE, 100, 100, 110, 300)); // remote inactive
    CHECK(t.g.drive(MotionSource::APP, 100, 100, 120, 300));     // waits for app input: nothing moved before
}

static void acquire_again_keeps_session()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    const uint16_t s = t.g.sessionId();
    const int stops = t.sink.stops;
    t.g.setOwner(MotionOwner::APP, 50);
    CHECK(t.g.sessionId() == s && t.sink.stops == stops);
}

static void new_session_each_acquire()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    const uint16_t a = t.g.sessionId();
    t.g.setOwner(MotionOwner::REMOTE, 10);
    t.g.setOwner(MotionOwner::APP, 20);
    CHECK(t.g.sessionId() != 0 && t.g.sessionId() != a);
    CHECK(!t.g.acceptAppFrame(a, 1, 30)); // the old session is dead
}

static void sequence_rules()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    const uint16_t s = t.g.sessionId();
    CHECK(t.g.acceptAppFrame(s, 40000, 1));        // first frame: any seq
    CHECK(!t.g.acceptAppFrame(s, 40000, 2));       // duplicate
    CHECK(!t.g.acceptAppFrame(s, 39999, 3));       // older
    CHECK(t.g.acceptAppFrame(s, 40001, 4));
    CHECK(t.g.acceptAppFrame(s, (uint16_t)(40001 + 32767), 5)); // largest forward step
    CHECK(!t.g.acceptAppFrame(s, (uint16_t)(40001 + 32767 + 32768), 6)); // half-range jump is "older"
    CHECK(!t.g.acceptAppFrame((uint16_t)(s + 1), 50000, 7)); // wrong session
}

static void sequence_wraps()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    const uint16_t s = t.g.sessionId();
    CHECK(t.g.acceptAppFrame(s, 65535, 1));
    CHECK(t.g.acceptAppFrame(s, 0, 2));
    CHECK(t.g.acceptAppFrame(s, 1, 3));
    CHECK(!t.g.acceptAppFrame(s, 65535, 4));
}

static void frames_rejected_when_not_app_owner()
{
    Rig t(MotionOwner::REMOTE);
    CHECK(!t.g.acceptAppFrame(1, 1, 0));
    CHECK(!t.g.acceptAppFrame(0, 1, 0));
}

static void release_hands_back_with_fresh_input_rule()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    t.g.drive(MotionSource::APP, 100, 100, 10, 300);
    t.g.setOwner(MotionOwner::REMOTE, 20);
    CHECK(!t.g.moving() && t.g.sessionId() == 0);
    CHECK(!t.g.drive(MotionSource::REMOTE, 200, 200, 30, 300)); // stick still held forward
    CHECK(!t.g.moving());
    CHECK(t.g.drive(MotionSource::REMOTE, 0, 0, 40, 300));      // centred
    CHECK(t.g.drive(MotionSource::REMOTE, 150, 150, 50, 300));  // fresh input
    CHECK(t.sink.l == 150);
}

static void remote_connect_normal_has_no_centre_rule()
{
    Rig t(MotionOwner::NONE);
    t.g.setOwner(MotionOwner::REMOTE, 0);
    CHECK(t.g.drive(MotionSource::REMOTE, 100, 100, 1, 300));
}

static void session_idle_timeout()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 1000);
    const uint16_t s = t.g.sessionId();
    t.g.drive(MotionSource::APP, 100, 100, 1000, 300);
    CHECK(t.g.update(1000 + IDLE - 1) == StopReason::LEASE_EXPIRED); // lease first, session still alive
    CHECK(t.g.owner() == MotionOwner::APP);
    CHECK(t.g.acceptAppFrame(s, 1, 1000 + IDLE - 1));               // renews the session
    CHECK(t.g.update(1000 + IDLE) == StopReason::NONE);
    CHECK(t.g.update(1000 + 2 * IDLE - 1) == StopReason::SESSION_EXPIRED);
    CHECK(t.g.owner() == MotionOwner::NONE && t.g.sessionId() == 0 && !t.g.moving());
    CHECK(!t.g.acceptAppFrame(s, 2, 1000 + 2 * IDLE));
}

static void lease_expiry_keeps_app_session()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0);
    const uint16_t s = t.g.sessionId();
    t.g.drive(MotionSource::APP, 100, 100, 0, 300);
    CHECK(t.g.update(300) == StopReason::LEASE_EXPIRED);
    CHECK(t.g.sessionId() == s);
    CHECK(t.g.acceptAppFrame(s, 5, 400) && t.g.drive(MotionSource::APP, 100, 100, 400, 300));
}

static void blocks_owner_change_does_not_touch_motors()
{
    Rig t(MotionOwner::REMOTE);
    t.g.setOwner(MotionOwner::APP, 0, /*stopMotion=*/false);
    CHECK(t.sink.stops == 0);
    CHECK(t.g.owner() == MotionOwner::APP);
}

static void no_sink_is_safe()
{
    MotionGate g;
    CHECK(!g.drive(MotionSource::SAFETY, 1, 1, 0, 0));
    g.stop();
    CHECK(g.update(0) == StopReason::NONE);
}

static void profile_switch_requires_neutral_with_same_owner()
{
    Rig t(MotionOwner::REMOTE);
    CHECK(t.g.drive(MotionSource::REMOTE, 100, 100, 10, 300));
    t.g.stop();
    t.g.requireRemoteCentre();
    CHECK(t.g.owner() == MotionOwner::REMOTE && !t.g.moving());
    CHECK(!t.g.drive(MotionSource::REMOTE, 100, 100, 20, 300));
    CHECK(t.g.drive(MotionSource::REMOTE, 0, 0, 30, 300));
    CHECK(t.g.drive(MotionSource::REMOTE, 100, 100, 40, 300));
}

int main()
{
    lease_expires(); lease_renewed_by_next_request(); no_lease_when_zero_ms(); zero_drive_stops_and_clears_lease();
    blocked_removes_forward_keeps_turn(); unblocking_applies_the_standing_request();
    stale_request_expires_even_while_blocked(); blocked_does_not_move_a_parked_robot();
    lease_survives_clock_wrap(); non_owner_cannot_drive(); stop_overrides_any_owner();
    profile_switch_requires_neutral_with_same_owner();
    safety_drive_ignores_owner_and_lease(); app_takes_control_from_remote(); acquire_again_keeps_session();
    new_session_each_acquire(); sequence_rules(); sequence_wraps(); frames_rejected_when_not_app_owner();
    release_hands_back_with_fresh_input_rule(); remote_connect_normal_has_no_centre_rule();
    session_idle_timeout(); lease_expiry_keeps_app_session(); blocks_owner_change_does_not_touch_motors();
    no_sink_is_safe();
    printf(failures ? "motion gate: %d FAILED\n" : "motion gate OK\n", failures);
    return failures ? 1 : 0;
}
