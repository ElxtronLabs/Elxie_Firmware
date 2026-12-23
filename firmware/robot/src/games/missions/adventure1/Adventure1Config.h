#ifndef ADVENTURE1_CONFIG_H
#define ADVENTURE1_CONFIG_H

#include <stdint.h>

#include "../MissionConfig.h"

// Adventure 1 (Hello, ELXIE!) mission values. Starting values, none validated on the robot.

namespace mission
{
namespace cfg
{
// Mission 1.1 Zoom Zoom
constexpr int32_t SPIN_MIN_MILLIDEG = 330000; // about a full turn, a little under to allow for gyro error
constexpr uint32_t SPIN_BREAK_MS = 400;     // not spinning for this long starts the count again

// Mission 1.2 Go & Stop
constexpr uint8_t GOSTOP_CLEAN_ROUNDS = 5;     // clean rounds that finish the mission
constexpr uint8_t GOSTOP_STREAK_BONUS = 3;     // clean rounds in a row for the bonus
constexpr uint32_t GOSTOP_START_MS = 1500;     // "get ready" before the first signal and between rounds
constexpr uint32_t GOSTOP_GO_MIN_MS = 3000;    // how long GO shows (varies by attempt and round)
constexpr uint32_t GOSTOP_GO_MAX_MS = 5000;
constexpr uint32_t GOSTOP_STOP_MIN_MS = 2500;  // how long STOP shows
constexpr uint32_t GOSTOP_STOP_MAX_MS = 4000;
constexpr uint32_t GOSTOP_REACT_MS = 1500;     // driving must begin this soon after GO
constexpr uint32_t GOSTOP_STOP_GRACE_MS = 1200; // wheels must be still this soon after STOP, and stay still
constexpr uint8_t GOSTOP_MISSES_BEFORE_HINT = 2;

// Mission 1.3 Park in the Garage
constexpr int16_t PARK_NEAR_CM = 5;            // parked zone: the wall reads between NEAR and FAR
constexpr int16_t PARK_FAR_CM = 10;
constexpr int16_t PARK_FLASH_FAR_CM = 60;      // at this distance or more (or no echo) the green flash is at its slowest
constexpr uint32_t PARK_HOLD_MS = 3000;        // wheels at rest, wall in the zone, this long
constexpr uint32_t PARK_DROPOUT_MS = 400;      // a missing echo this long does not break the hold
constexpr int16_t PARK_LEAVE_CM = 25;          // the wall reads this far or more = left the garage
constexpr uint32_t PARK_LEAVE_HOLD_MS = 400;
constexpr int16_t PARK_BUMP_NEAR_CM = 20;      // a bump only counts with the wall this close (or no echo)
constexpr uint32_t PARK_BUMP_SETTLE_MS = 300;  // ... and after driving forward this long (start-up jolts)
constexpr uint32_t PARK_TOO_CLOSE_MS = 1500;   // stopped nearer than NEAR this long: nudge to back up
constexpr uint32_t PARK_LEAVE_WAIT_MS = 15000; // after the first park: time to start driving out
constexpr uint32_t PARK_SECOND_WAIT_MS = 45000; // after leaving: time to park again
constexpr uint8_t PARK_STOP_CM = 3;            // collision stop while parking, below PARK_NEAR_CM so overshoot (yellow) is reachable (Free Ride: 15)
constexpr uint8_t PARK_CLEAR_CM = 6;
// "Creep into place": small forward pushes near the wall. All four need tuning on the robot.
constexpr uint8_t PARK_CREEP_PUSHES = 3;         // separate pushes on one approach
constexpr int16_t PARK_CREEP_NEAR_CM = 30;       // a push counts when it starts this close, still outside the zone
constexpr uint32_t PARK_PUSH_MIN_MS = 100;       // shorter is a twitch
constexpr uint32_t PARK_PUSH_RELEASE_MS = 150;   // wheels at rest this long = the stick was released

// Mission 1.4 Special Delivery. Distance is dead-reckoned from accepted wheel output (no encoder).
constexpr int32_t DELIVERY_FULL_SPEED_MM_S = 300; // assumed speed at output 255: NOT measured, calibrate
constexpr int32_t DELIVERY_TARGET_MM = 600;       // the set distance
constexpr int32_t DELIVERY_TOLERANCE_MM = 200;    // accepted: target +- this
constexpr int32_t DELIVERY_MIN_DRIVE_MM = 100;    // a shorter drive is a tap: ignored silently
constexpr uint32_t DELIVERY_CRUISE_WINDOW_MS = 1000; // cruise level = peak output in this window before the stop
constexpr int32_t DELIVERY_GENTLE_MAX_DECEL = 400;   // output units/s from 80 % of cruise to rest, at most
// "Stop for the Happy lights". All three need tuning on the robot.
constexpr int32_t DELIVERY_CUE_MM = 200;           // travel estimate at which the lights play, once per delivery
constexpr uint32_t DELIVERY_CUE_RESPONSE_MS = 2000; // the wheels must come to rest this soon after they start
constexpr uint32_t DELIVERY_CUE_RESUME_MS = 4000;  // a cue stop inside the target window that is never left is the delivery
static_assert(DELIVERY_CUE_MM >= DELIVERY_MIN_DRIVE_MM && DELIVERY_CUE_MM < DELIVERY_TARGET_MM - DELIVERY_TOLERANCE_MM,
              "the cue comes partway through the delivery");
} // namespace cfg
} // namespace mission

#endif // ADVENTURE1_CONFIG_H
