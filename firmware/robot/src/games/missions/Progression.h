#ifndef MISSION_PROGRESSION_H
#define MISSION_PROGRESSION_H

#include "MissionTypes.h"

// Unlock and total rules (Game Guide, ARCHITECTURE §7): all missions of an open adventure are
// available, passing the adventure's last mission (the checkride) with one star opens the next
// adventure. Stars: best per mission, 0..3, replay keeps the highest.

namespace mission
{
namespace progression
{
inline uint8_t adventureOf(MissionId m)
{
    const uint8_t n = (uint8_t)m;
    if (n >= 1 && n <= 4) return 1;
    if (n >= 5 && n <= 10) return 2;
    if (n >= 11 && n <= 15) return 3;
    if (n >= 16 && n <= 22) return 4;
    return 0;
}

inline MissionId checkrideOf(uint8_t adventure)
{
    switch (adventure)
    {
    case 1: return MissionId::M1_4;
    case 2: return MissionId::M2_6;
    case 3: return MissionId::M3_5;
    case 4: return MissionId::M4_7;
    default: return MissionId::NONE;
    }
}

inline bool isCheckride(MissionId m) { return m != MissionId::NONE && checkrideOf(adventureOf(m)) == m; }

inline bool unlocked(MissionId m, const uint8_t (&best)[MISSION_COUNT])
{
    const uint8_t adv = adventureOf(m);
    if (adv == 0) return false;
    if (adv == 1) return true;
    return best[(uint8_t)checkrideOf(adv - 1) - 1] >= 1;
}

// Sum of best stars, each capped at 3 (66 in all, 30 for the first ten missions).
inline uint16_t totalStars(const uint8_t (&best)[MISSION_COUNT], uint8_t firstMissions = MISSION_COUNT)
{
    uint16_t sum = 0;
    for (uint8_t i = 0; i < firstMissions && i < MISSION_COUNT; i++)
        sum += best[i] > 3 ? 3 : best[i];
    return sum;
}
} // namespace progression
} // namespace mission

#endif // MISSION_PROGRESSION_H
