#ifndef MISSION_PROGRESSION_H
#define MISSION_PROGRESSION_H

#include "MissionTypes.h"

// Each mission opens after all earlier missions have at least one star. The first
// mission of an adventure therefore requires the preceding adventure to be complete.
// Replays keep the best score per mission, 0..3.

// Test builds only (env esp32s3_sim_unlocked): every mission is open, for the simulated child.
#if defined(ELXIE_SIM_UNLOCK_ALL) && !defined(ELXIE_SIM_PROFILES)
#error "ELXIE_SIM_UNLOCK_ALL needs ELXIE_SIM_PROFILES: for real profiles use a development build with ELXIE_DEV_UNLOCK_ALL"
#endif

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

// ELXIE_DEV_UNLOCK_ALL (development build esp32s3_unlocked only): every mission is open, so a later
// adventure can be tried without first winning the earlier ones. No stars are written.
#if defined(ELXIE_DEV_UNLOCK_ALL) && !defined(ELXIE_DEV_BUILD)
#error "ELXIE_DEV_UNLOCK_ALL is for development builds only"
#endif

inline bool unlocked(MissionId m, const uint8_t (&best)[MISSION_COUNT])
{
    const uint8_t mission = static_cast<uint8_t>(m);
    if (!mission || mission > MISSION_COUNT) return false;
#if defined(ELXIE_SIM_UNLOCK_ALL) || defined(ELXIE_DEV_UNLOCK_ALL)
    (void)best;
#else
    for (uint8_t i = 0; i < mission - 1; ++i)
        if (!best[i]) return false;
#endif
    return true;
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
