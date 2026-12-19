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
} // namespace cfg
} // namespace mission

#endif // MISSION_CONFIG_H
