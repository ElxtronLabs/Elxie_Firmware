#ifndef ADVENTURE4_CONFIG_H
#define ADVENTURE4_CONFIG_H

#include <stdint.h>

#include "../MissionConfig.h"

// Adventure 4 (Road Builders) mission values. Starting values, none validated on the robot.
// The robot side (src/blocks/road_runner) measures the runs; these decide what counts.

namespace mission
{
namespace cfg
{
constexpr uint32_t ROAD_GOAL_MS = 15000;    // 4.1: follow the line this long in one run ("the set time")
constexpr uint32_t ROAD_RESUME_MS = 5000;   // 4.1 second star: follow this long after a roadblock
constexpr uint32_t ROAD_MIN_MS = 2000;      // a run must have followed this long for a finish or a
                                            // "left the road" to count (not just put down and picked up)
constexpr int32_t ROAD_LAP_DEG = 360;       // a lap without a start line: the heading turned this far while following
constexpr int32_t ROAD_LINE_MIN_DEG = 300;  // a lap with one: over the line again, and turned at least this far since the last time
constexpr int32_t ROAD_LINE_MISS_DEG = 390; // turned this far since the line: ELXIE missed it, the lap counts anyway
constexpr int32_t ROAD_LINE_WAIT_DEG = 60;  // over the line at that moment: wait this much farther for it
constexpr uint8_t ROAD_LAPS_BONUS = 3;      // 4.2 bonus: laps in one run
constexpr uint16_t ROAD_LONGER_PCT = 150;   // 4.3 bonus: a finish that took this % of the first one's time
constexpr int32_t ROAD_CURVE_MIN_DEG = 35;  // robot side (ELXIE cuts the inside of an S: a 60 degree bend turns it about 44): a turn this big, up to a straight or a turn the other way, is a curve
constexpr uint8_t ROAD_CURVES_BEND = 1;     // 4.3 second star: curves on the road
constexpr uint32_t ROAD_FURTHER_MS = 500;   // 4.4 second star: "further" = followed this much longer than at the last break
constexpr uint8_t ROAD_CURVES_BONUS = 3;    // 4.7 bonus: curves on the road
constexpr uint8_t ROAD_SPEEDS = 3;          // 1 slow, 2 medium, 3 fast
} // namespace cfg
} // namespace mission

#endif // ADVENTURE4_CONFIG_H
