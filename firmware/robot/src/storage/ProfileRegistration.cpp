#include "ProfileRegistration.h"

#include <string.h>
#include "../blocks/card_reader.h"

namespace profile_storage {
namespace {

bool samePending(const profiles::PendingLink& pending, const LinkIdentity& link, uint8_t card) {
    return pending.transactionId == link.transactionId &&
           pending.profileId == link.profileId && pending.card == card;
}

LinkReply existing(const profiles::ProfileState& state, const LinkIdentity& link, uint8_t card) {
    for (const auto& child : state.children) {
        if (child.id && child.linkTransactionId == link.transactionId)
            return {child.id == link.profileId && child.card == card
                ? LinkResult::AlreadyRegistered : LinkResult::Conflict};
    }
    return {LinkResult::Empty};
}

}  // namespace

LinkResult ProfileRegistration::open(uint32_t robotId, uint32_t generation,
                                     profiles::ProfileState& state) {
    if (!robotId || !generation) return LinkResult::Rejected;
    const auto result = banks_.load(state);
    if (result == LoadResult::Empty) return LinkResult::Empty;
    if (result != LoadResult::Ready) return LinkResult::RecoveryRequired;
    return state.robotId == robotId && state.generation == generation
        ? LinkResult::Registered : LinkResult::Rejected;
}

LinkResult ProfileRegistration::pending(uint32_t robotId, uint32_t generation,
                                        profiles::PendingLink& out) {
    out = {};
    profiles::ProfileState state;
    const auto result = open(robotId, generation, state);
    if (result != LinkResult::Registered) return result;
    if (!state.pendingLink.transactionId) return LinkResult::Empty;
    out = state.pendingLink;
    return LinkResult::PendingConfirmation;
}

bool ProfileRegistration::acceptsCard(uint8_t card) const {
    return card < profiles::kCardPatterns &&
           (card < cards::CARD_START || card >= cards::CARD_COUNT) &&
           (profileCardMask_ & (uint32_t{1} << card));
}

LinkResult ProfileRegistration::stage(const LinkIdentity& link, const char* displayName, uint8_t card) {
    if (!link.transactionId || !link.profileId || !displayName || !acceptsCard(card))
        return LinkResult::Rejected;

    profiles::ProfileState state;
    const auto result = open(link.robotId, link.generation, state);
    if (result != LinkResult::Registered) return result;

    const auto registered = existing(state, link, card).result;
    if (registered != LinkResult::Empty) {
        if (registered == LinkResult::AlreadyRegistered)
            for (const auto& child : state.children)
                if (child.id == link.profileId && strcmp(child.displayName, displayName) != 0)
                    return LinkResult::Conflict;
        return registered;
    }
    if (state.pendingLink.transactionId) {
        return samePending(state.pendingLink, link, card) &&
               strcmp(state.pendingLink.displayName, displayName) == 0
            ? LinkResult::PendingConfirmation : LinkResult::Conflict;
    }

    profiles::ProfileDirectory probe;
    if (!probe.restore(state) || !probe.link(link.profileId, card, displayName)) return LinkResult::Rejected;
    auto& pending = state.pendingLink;
    pending.transactionId = link.transactionId;
    pending.profileId = link.profileId;
    pending.card = card;
    memcpy(pending.displayName, displayName, strlen(displayName) + 1);

    if (banks_.save(state)) return LinkResult::PendingConfirmation;
    const auto reopened = open(link.robotId, link.generation, state);
    if (reopened != LinkResult::Registered) return LinkResult::RecoveryRequired;
    return samePending(state.pendingLink, link, card) &&
           strcmp(state.pendingLink.displayName, displayName) == 0
        ? LinkResult::PendingConfirmation : LinkResult::StorageError;
}

LinkReply ProfileRegistration::confirm(const LinkIdentity& link, uint8_t confirmedCard) {
    if (!link.transactionId || !link.profileId) return {LinkResult::Rejected};
    profiles::ProfileState state;
    const auto result = open(link.robotId, link.generation, state);
    if (result != LinkResult::Registered) return {result};
    const auto registered = existing(state, link, confirmedCard);
    if (registered.result != LinkResult::Empty) return registered;
    if (!samePending(state.pendingLink, link, confirmedCard)) return {LinkResult::Conflict};
    return finish(state, link, confirmedCard, state.pendingLink);
}

LinkReply ProfileRegistration::commit(const LinkIdentity& link, const char* displayName, uint8_t card) {
    if (!link.transactionId || !link.profileId || !displayName || !acceptsCard(card))
        return {LinkResult::Rejected};
    profiles::ProfileState state;
    const auto result = open(link.robotId, link.generation, state);
    if (result != LinkResult::Registered) return {result};
    const auto registered = existing(state, link, card);
    if (registered.result == LinkResult::AlreadyRegistered) {
        for (const auto& child : state.children)
            if (child.id == link.profileId && strcmp(child.displayName, displayName) != 0)
                return {LinkResult::Conflict};
        return registered;
    }
    if (registered.result != LinkResult::Empty) return registered;

    profiles::PendingLink pending;
    pending.transactionId = link.transactionId;
    pending.profileId = link.profileId;
    pending.card = card;
    const auto length = strlen(displayName);
    if (length > profiles::kNameBytes) return {LinkResult::Rejected};
    memcpy(pending.displayName, displayName, length + 1);
    profiles::ProfileDirectory probe;
    if (!probe.restore(state) || !probe.link(link.profileId, card, displayName)) return {LinkResult::Rejected};
    state.pendingLink = {};  // a stale record from an interrupted older attempt never blocks
    return finish(state, link, card, pending);
}

LinkReply ProfileRegistration::finish(profiles::ProfileState& state, const LinkIdentity& link,
                                      uint8_t confirmedCard, const profiles::PendingLink& pendingRef) {
    const profiles::PendingLink pending = pendingRef;  // pendingRef may alias state.pendingLink
    if (state.syncRevision == UINT64_MAX) return {LinkResult::StorageError};
    state.pendingLink = {};
    profiles::ProfileDirectory directory;
    if (!directory.restore(state)) return {LinkResult::RecoveryRequired};
    if (!directory.link(link.profileId, pending.card, pending.displayName)) return {LinkResult::RecoveryRequired};
    if (!state.activeId) directory.selectCard(pending.card);
    state = directory.snapshot();
    for (auto& child : state.children)
        if (child.id == link.profileId) child.linkTransactionId = link.transactionId;
    ++state.syncRevision;

    if (!banks_.save(state)) {
        if (open(link.robotId, link.generation, state) != LinkResult::Registered)
            return {LinkResult::RecoveryRequired};
        if (existing(state, link, confirmedCard).result != LinkResult::AlreadyRegistered)
            return {LinkResult::StorageError};
    }
    LinkReply committed{LinkResult::Registered};
    committed.greeting.profileId = link.profileId;
    memcpy(committed.greeting.displayName, pending.displayName, sizeof committed.greeting.displayName);
    return committed;
}

}  // namespace profile_storage
