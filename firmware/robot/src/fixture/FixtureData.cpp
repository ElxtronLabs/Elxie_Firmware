#ifdef ELXIE_SYNC_FIXTURE
#include "FixtureData.h"

namespace fixture {
profiles::ProfileState seed() {
    profiles::ProfileState state{kRobot, kGeneration};
    profiles::ProfileDirectory directory;
    directory.restore(state);
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT >= 1) {
        directory.link(kMaya, 12, "Maya");
        directory.selectCard(12);
    }
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT >= 2) directory.link(kArun, 13, "Arun");
    state = directory.snapshot();
    state.syncRevision = kSeedRevision;
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT >= 1) {
        state.children[0].progress = {1, {1}};
        state.children[0].evidence[0] = 1;
        state.children[0].petScore = 17;
    }
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT >= 2) {
        state.children[1].progress = {1, {3}};
        state.children[1].evidence[0] = 7;
        state.children[1].petScore = 63;
    }
    return state;
}

bool matches(const profiles::ProfileState& state) {
    if (!state.valid() || state.robotId != kRobot || state.generation != kGeneration ||
        state.syncRevision < kSeedRevision || state.pendingLink.transactionId) return false;
    for (const auto& child : state.children)
        if (child.id && !(kCardMask & (uint32_t{1} << child.card))) return false;
    return true;
}
}  // namespace fixture
#endif
