#ifdef ELXIE_SYNC_FIXTURE
#include "FixtureData.h"

namespace fixture {
profiles::ProfileState seed() {
    profiles::ProfileState state{kRobot, kGeneration};
    profiles::ProfileDirectory directory;
    directory.restore(state);
    directory.link(kMaya, 12, "Maya");
    directory.link(kArun, 13, "Arun");
    directory.selectCard(12);
    state = directory.snapshot();
    state.syncRevision = kSeedRevision;
    state.children[0].progress = {1, {1}};
    state.children[1].progress = {1, {3}};
    state.children[0].petScore = 17;
    state.children[1].petScore = 63;
    return state;
}

bool matches(const profiles::ProfileState& state) {
    const auto& maya = state.children[0];
    const auto& arun = state.children[1];
    const bool initial = state.syncRevision == kSeedRevision &&
                         maya.progress.bestStars[0] == 1 && maya.progress.revision == 1;
    const bool advanced = state.syncRevision == kSeedRevision + 1 &&
                          maya.progress.bestStars[0] == 2 && maya.progress.revision == 2;
    return state.robotId == kRobot && state.generation == kGeneration && state.activeId == kMaya &&
           !state.missionJournalSize && !state.pendingLink.transactionId && !state.cloudAckRevision &&
           maya.id == kMaya && maya.petScore == 17 && arun.id == kArun && arun.petScore == 63 &&
           arun.progress.bestStars[0] == 3 && arun.progress.revision == 1 && (initial || advanced);
}
}  // namespace fixture
#endif
