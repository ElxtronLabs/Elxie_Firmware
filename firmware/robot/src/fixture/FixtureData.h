#pragma once

#include "../profiles/ProfileState.h"

namespace fixture {
inline constexpr uint32_t kRobot = 4242001;
inline constexpr uint32_t kGeneration = 1;
inline constexpr uint32_t kMaya = 101;
inline constexpr uint32_t kArun = 202;
inline constexpr uint64_t kSeedRevision = 9007199254740993ULL;
inline constexpr char kDirectory[] = "/ffat/sync-fixture";
inline constexpr char kDeviceName[] = "ELXIE Sync Fixture";

profiles::ProfileState seed();
bool matches(const profiles::ProfileState& state);
}  // namespace fixture
