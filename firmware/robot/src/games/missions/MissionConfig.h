#ifndef MISSION_CONFIG_H
#define MISSION_CONFIG_H

#include <stdint.h>

// Mission timings and thresholds in one place. Starting values chosen by the firmware developer
// (2026-12-19) for Mission 1.1; none is a validated measurement and all need tuning on the robot.

namespace mission
{
namespace cfg
{
constexpr uint32_t PREPARE_MS = 1000;       // ELXIE's introduction before play starts
constexpr uint32_t ACTION_HOLD_MS = 300;    // an action counts once held this long
constexpr int16_t ACTION_MIN_OUT = 77;      // 30 % of full wheel output (255)
constexpr int16_t REST_MAX_OUT = 5;         // wheels at or below this count as stopped
constexpr uint32_t STOP_HOLD_MS = 300;      // stopped this long after moving = a confirmed stop
constexpr int32_t SPIN_MIN_MILLIDEG = 330000; // about a full turn, a little under to allow for gyro error
constexpr uint32_t SPIN_BREAK_MS = 400;     // not spinning for this long starts the count again
constexpr uint32_t YAW_MAX_DT_MS = 100;     // longest gap one gyro sample may stand for
constexpr uint32_t HINT_NUDGE_MS = 20000;   // no progress this long: ELXIE nudges
constexpr uint32_t HINT_EXAMPLE_MS = 40000; // and then shows an example (it never gives the answer)
constexpr uint32_t COMMIT_WARN_MS = 5000;   // commit still unresolved: tell the child about the save problem
constexpr uint8_t MAX_CONFLICT_RETRIES = 3;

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
constexpr int16_t PARK_NEAR_CM = 7;            // parked zone: the wall reads between NEAR and FAR
constexpr int16_t PARK_FAR_CM = 14;
constexpr uint32_t PARK_HOLD_MS = 600;         // wheels at rest, wall in the zone, this long
constexpr uint32_t PARK_DROPOUT_MS = 400;      // a missing echo this long does not break the hold
constexpr int16_t PARK_LEAVE_CM = 25;          // the wall reads this far or more = left the garage
constexpr uint32_t PARK_LEAVE_HOLD_MS = 400;
constexpr int16_t PARK_BUMP_NEAR_CM = 20;      // a bump only counts with the wall this close (or no echo)
constexpr uint32_t PARK_BUMP_SETTLE_MS = 300;  // ... and after driving forward this long (start-up jolts)
constexpr uint32_t PARK_TOO_CLOSE_MS = 1500;   // stopped nearer than NEAR this long: nudge to back up
constexpr uint32_t PARK_LEAVE_WAIT_MS = 15000; // after the first park: time to start driving out
constexpr uint32_t PARK_SECOND_WAIT_MS = 45000; // after leaving: time to park again
constexpr uint8_t PARK_STOP_CM = 6;            // collision stop while parking (Free Ride: 15)
constexpr uint8_t PARK_CLEAR_CM = 9;

// Mission 1.4 Special Delivery. Distance is dead-reckoned from accepted wheel output (no encoder).
constexpr int32_t DELIVERY_FULL_SPEED_MM_S = 300; // assumed speed at output 255: NOT measured, calibrate
constexpr int32_t DELIVERY_TARGET_MM = 600;       // the set distance
constexpr int32_t DELIVERY_TOLERANCE_MM = 200;    // accepted: target +- this
constexpr int32_t DELIVERY_MIN_DRIVE_MM = 100;    // a shorter drive is a tap: ignored silently
constexpr uint32_t DELIVERY_CRUISE_WINDOW_MS = 1000; // cruise level = peak output in this window before the stop
constexpr int32_t DELIVERY_GENTLE_MAX_DECEL = 400;   // output units/s from 80 % of cruise to rest, at most
} // namespace cfg
} // namespace mission

#endif // MISSION_CONFIG_H
