#include "ProfileState.h"

namespace profiles {
namespace {

// Encoding validation only. The app and OLED must agree on supported glyphs.
bool validName(const char* name) {
    unsigned index = 0;
    while (index <= kNameBytes && name[index]) {
        const auto lead = static_cast<uint8_t>(name[index++]);
        if (lead < 0x20 || lead == 0x7f) return false;
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        const unsigned count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        for (unsigned i = 0; i < count; ++i) {
            if (index >= kNameBytes) return false;
            const auto next = static_cast<uint8_t>(name[index++]);
            if (next < 0x80 || next > 0xbf) return false;
            if (i == 0 && ((lead == 0xe0 && next < 0xa0) ||
                           (lead == 0xed && next >= 0xa0) ||
                           (lead == 0xf0 && next < 0x90) ||
                           (lead == 0xf4 && next >= 0x90))) return false;
        }
    }
    return index > 0 && index <= kNameBytes;
}

}  // namespace

bool ProfileState::valid() const {
    if (!robotId || !generation || cloudAckRevision > syncRevision) return false;
    bool activeFound = !activeId;
    for (const auto& child : children) {
        if (!child.id) continue;
        if (child.card >= kCardPatterns || !validName(child.displayName) || child.petScore > 100)
            return false;
        for (auto stars : child.progress.bestStars)
            if (stars > 3) return false;
        if (child.id == activeId) activeFound = true;
    }
    if (pendingLink.transactionId) {
        if (!pendingLink.profileId || pendingLink.card >= kCardPatterns ||
            !validName(pendingLink.displayName)) return false;
        bool freeSlot = false;
        for (const auto& child : children) {
            if (!child.id) freeSlot = true;
            else if (child.id == pendingLink.profileId || child.card == pendingLink.card ||
                     child.linkTransactionId == pendingLink.transactionId) return false;
        }
        if (!freeSlot) return false;
    }
    if (missionJournalSize > kMissionJournalCapacity) return false;
    uint32_t lastAttempt = 0;
    uint64_t lastRevision = 0;
    for (unsigned i = 0; i < missionJournalSize; ++i) {
        const auto& entry = missionJournal[i];
        const auto missionId = static_cast<uint8_t>(entry.missionId);
        if (!entry.profileId || entry.attemptId <= lastAttempt ||
            entry.attemptId > reservedThrough || !missionId || missionId > mission::MISSION_COUNT ||
            !entry.stars || entry.stars > entry.bestStars || entry.bestStars > 3 ||
            !entry.progressRevision || entry.syncRevision <= lastRevision ||
            entry.syncRevision > syncRevision) return false;
        lastAttempt = entry.attemptId;
        lastRevision = entry.syncRevision;
    }
    return activeFound &&
           !(children[0].id && children[1].id &&
             (children[0].id == children[1].id || children[0].card == children[1].card ||
              (children[0].linkTransactionId &&
               children[0].linkTransactionId == children[1].linkTransactionId)));
}

void upgradeObjectives(ProfileState& state) {
    using namespace mission;
    // The old firmware used bit 2 for the bonus until 2026-12-22, then bit 4. Records merge both, so
    // 3, 5 and 7 all say "completion and bonus". Only Adventure 1 could be saved with bit 2.
    constexpr unsigned firstCardMission = static_cast<unsigned>(MissionId::M2_1) - 1;
    constexpr unsigned lastMission = static_cast<unsigned>(MissionId::M2_6) - 1;
    constexpr unsigned cakeMission = static_cast<unsigned>(MissionId::M2_3) - 1;
    constexpr uint32_t bonusResult = OBJECTIVE_COMPLETION | OBJECTIVE_BONUS;
    constexpr uint32_t oldBonusResult = OBJECTIVE_COMPLETION | OBJECTIVE_ANOTHER;
    bool changed = false;
    for (auto& child : state.children) {
        if (!child.id) continue;
        bool childChanged = false;
        for (unsigned i = 0; i < MISSION_COUNT; ++i) {
            auto& stars = child.progress.bestStars[i];
            auto& evidence = child.evidence[i];
            if (!stars && !evidence) continue;
            if (stars == 1 && evidence == OBJECTIVE_COMPLETION && i <= lastMission) continue;
            const bool known = stars == 3 && i <= lastMission &&
                (evidence == bonusResult ||
                 (i < firstCardMission && (evidence == oldBonusResult || evidence == OBJECTIVE_MASK)));
            if (known && state.syncRevision != UINT64_MAX && child.progress.revision != UINT32_MAX) {
                evidence = bonusResult;
                stars = objectiveStars(evidence);
                childChanged = true;
            }
            // 2.3's old bonus was any run ending in Happy: two objectives, but the second could be
            // today's "Happy at the end" instead. The mark stays where the child saw it.
            if (!known || i == cakeMission) child.reviewMissions |= uint32_t{1} << i;
        }
        if (childChanged) ++child.progress.revision;
        changed = changed || childChanged;
    }
    if (changed) ++state.syncRevision;
}

bool ProfileDirectory::restore(const ProfileState& state) {
    if (!state.valid()) return false;
    state_ = state;
    return true;
}

bool ProfileDirectory::link(uint32_t id, uint8_t card, const char* name) {
    if (!state_.robotId || !id || card >= kCardPatterns || !name || !validName(name))
        return false;
    Child* freeSlot = nullptr;
    for (auto& child : state_.children) {
        if (child.id && (child.id == id || child.card == card)) return false;
        if (!freeSlot && !child.id) freeSlot = &child;
    }
    if (!freeSlot) return false;
    Child linked{};
    linked.id = id;
    linked.card = card;
    for (unsigned i = 0; name[i]; ++i) linked.displayName[i] = name[i];
    *freeSlot = linked;
    return true;
}

bool ProfileDirectory::selectCard(uint8_t card) {
    for (const auto& child : state_.children) {
        if (child.id && child.card == card) {
            state_.activeId = child.id;
            return true;
        }
    }
    return false;
}

mission::ProfileInfo ProfileDirectory::active() const {
    if (!state_.activeId) return {};
    return {true, state_.robotId, state_.generation, state_.activeId};
}

bool ProfileDirectory::read(uint32_t id, uint32_t generation,
                            mission::ProgressView& out) const {
    if (!id || state_.activeId != id || state_.generation != generation) return false;
    for (const auto& child : state_.children) {
        if (child.id == id) {
            out = child.progress;
            return true;
        }
    }
    return false;
}

}  // namespace profiles
