#ifndef ADVENTURE3_CONFIG_H
#define ADVENTURE3_CONFIG_H

#include <stdint.h>

#include "../MissionConfig.h"

// Adventure 3 (ELXIE Can See!) mission values. Starting values, none validated on the robot.
// The robot side (src/blocks/bat_ears) uses the same distances, so what ELXIE does and what the
// mission judges agree.

namespace mission
{
namespace cfg
{
// Seeing (all missions)
constexpr int16_t SEE_CM = 20;             // something this close in front is "seen" (decision 2026-12-23)
constexpr int16_t SEE_CLEAR_CM = 30;       // and gone again once farther than this (or no echo) ...
constexpr uint32_t SEE_CLEAR_HOLD_MS = 300; // ... for this long
constexpr int16_t SEE_LATE_CM = 8;         // first seen closer than this: it came in too late to stop for
constexpr uint32_t SEE_FREEZE_MS = 500;    // wheels at rest this soon after seeing it = stopped in time
constexpr uint32_t SEE_MOVING_RECENT_MS = 200; // driving this recently still counts as driving (reversals pass 0)

// Mission 3.1 Peekaboo!
constexpr uint8_t PEEKABOO_WIN = 3; // stops on sight that win the mission
constexpr uint32_t PEEKABOO_LONG_MS = 3000; // second star: one peekaboo held this long

// Mission 3.2 Freeze!
constexpr uint8_t FREEZE_ROUNDS = 6;     // rounds (red lights) in one game
constexpr uint8_t FREEZE_WIN = 5;        // correct rounds that win a game
constexpr uint32_t FREEZE_RED_MIN_MS = 500; // a red light shorter than this is not a round

// Mission 3.3 Teach ELXIE to Stop
constexpr uint8_t TEACH_RUNS = 2; // second star: separate runs (STOP sent again) in which STOP worked

// Mission 3.4 Silly Rules
constexpr uint8_t STORY_SCENES = 3;         // different scenes solved that win the mission
constexpr uint8_t STORY_STREAK = 3;         // bonus: scenes in a row solved on the first try
constexpr uint32_t CLEAR_ROAD_MS = 3000;    // robot side: ELXIE rolls this long with nothing in front

// Mission 3.5 Treasure Guard
constexpr uint8_t GUARD_PLANS = 2;         // second star: different commands with GUARD_WIN triggers each
constexpr uint8_t GUARD_WIN = 3;           // triggers in one guard that win the mission
constexpr uint32_t GUARD_BONUS_MS = 60000; // the bonus: that guard lasted a minute
} // namespace cfg
} // namespace mission

#endif // ADVENTURE3_CONFIG_H
