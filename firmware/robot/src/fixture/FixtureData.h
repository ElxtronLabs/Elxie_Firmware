#pragma once

#include "../profiles/ProfileState.h"

namespace fixture {
#ifndef ELXIE_FIXTURE_PROFILE_COUNT
#define ELXIE_FIXTURE_PROFILE_COUNT 2
#endif
static_assert(ELXIE_FIXTURE_PROFILE_COUNT >= 0 && ELXIE_FIXTURE_PROFILE_COUNT <= 2,
              "Fixture profile count must be 0, 1 or 2");
inline constexpr uint32_t kRobot = 4242001;
inline constexpr uint32_t kGeneration = ELXIE_FIXTURE_PROFILE_COUNT == 2 ? 1 :
                                       ELXIE_FIXTURE_PROFILE_COUNT == 0 ? 2 : 3;
inline constexpr uint32_t kMaya = 101;
inline constexpr uint32_t kArun = 202;
inline constexpr uint64_t kSeedRevision = 9007199254740993ULL;
inline constexpr const char* kDirectory = ELXIE_FIXTURE_PROFILE_COUNT == 2 ? "/ffat/sync-fixture" :
    ELXIE_FIXTURE_PROFILE_COUNT == 0 ? "/ffat/sync-fixture-empty" : "/ffat/sync-fixture-one";
inline constexpr char kDeviceName[] = "ELXIE Sync Fixture";
// 31 is an unallocated virtual card for capacity/error tests. Physical cards are 12/13.
inline constexpr uint32_t kCardMask = (uint32_t{1} << 12) | (uint32_t{1} << 13) | (uint32_t{1} << 31);

profiles::ProfileState seed();
bool matches(const profiles::ProfileState& state);
}  // namespace fixture
