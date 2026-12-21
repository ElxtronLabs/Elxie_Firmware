#include "ProfileLinkService.h"

#include <stdlib.h>
#include <string.h>

namespace profiles {
namespace {

using product::LinkStatus;

bool parseDecimal(const char* text, uint64_t max, uint64_t& out) {
    if (!text || !*text || text[0] == '0') return false;  // no leading zeros: one spelling per id
    uint64_t value = 0;
    for (const char* p = text; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
        const unsigned digit = static_cast<unsigned>(*p - '0');
        if (value > (UINT64_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (value > max) return false;
    out = value;
    return true;
}

LinkStatus mapResult(profile_storage::LinkResult result) {
    using R = profile_storage::LinkResult;
    switch (result) {
    case R::Registered:
    case R::AlreadyRegistered: return LinkStatus::OK;
    case R::Conflict:
    case R::Rejected: return LinkStatus::INVALID_PROFILE;
    default: return LinkStatus::STORAGE_FAILURE;
    }
}

const Child* childForTransaction(const ProfileState& state, uint64_t tx) {
    for (const auto& child : state.children)
        if (child.id && child.linkTransactionId == tx) return &child;
    return nullptr;
}

const Child* childForCard(const ProfileState& state, uint8_t card) {
    for (const auto& child : state.children)
        if (child.id && child.card == card) return &child;
    return nullptr;
}

bool hasFreeSlot(const ProfileState& state) {
    for (const auto& child : state.children)
        if (!child.id) return true;
    return false;
}

}  // namespace

void ProfileLinkService::fill(const Child& child, std::string& profileId, std::string& cardId) {
    profileId = std::to_string(static_cast<unsigned long>(child.id));
    cardId = std::to_string(static_cast<unsigned>(child.card));
}

void ProfileLinkService::pump() {
    if (!job_.running) return;
    profile_storage::LinkResult result;
    if (!host_.takeResult(result)) return;
    job_.running = false;
    job_.finished = true;
    job_.status = mapResult(result);
}

bool ProfileLinkService::sameJob(uint64_t tx, uint32_t profileId, const char* name) const {
    return job_.transactionId == tx && job_.profileId == profileId && job_.name == name;
}

bool ProfileLinkService::presentCard(uint8_t& card, bool& mockCard) {
    mockCard = false;
    if (host_.presentCard(card)) return true;
    if constexpr (kDevMockCardEnabled) {
        if (host_.slotEmpty()) {
            card = kDevMockCard;
            mockCard = true;
            return true;
        }
    }
    return false;
}

LinkStatus ProfileLinkService::begin(std::string& linkId, std::string& cardId) {
    pump();
    if (!host_.ready()) return LinkStatus::INVALID_STATE;
    if (job_.running) return LinkStatus::BUSY;
    const ProfileState* state = host_.state();
    if (!state) return LinkStatus::BUSY;
    uint8_t card = 0;
    bool mockCard = false;
    if (!presentCard(card, mockCard)) return LinkStatus::CARD_NOT_PRESENT;
    if (childForCard(*state, card)) return LinkStatus::CARD_IN_USE;
    if (!hasFreeSlot(*state)) return LinkStatus::PROFILE_LIMIT;

    const uint32_t now = host_.nowMs();
    const bool fresh = session_.open && now - session_.startedMs < kLinkTtlMs;
    if (fresh && (session_.card != card || session_.mockCard != mockCard)) return LinkStatus::BUSY;
    if (!fresh) {
        uint64_t tx = 0;
        for (unsigned attempt = 0; attempt < 8 && !tx; ++attempt) {
            const uint64_t candidate = host_.randomId();
            if (candidate && !childForTransaction(*state, candidate) &&
                candidate != state->pendingLink.transactionId) tx = candidate;
        }
        if (!tx) return LinkStatus::STORAGE_FAILURE;
        session_ = {true, tx, card, now, mockCard};
    }
    linkId = std::to_string(static_cast<unsigned long long>(session_.transactionId));
    cardId = std::to_string(static_cast<unsigned>(card));
    return LinkStatus::OK;
}

LinkStatus ProfileLinkService::commit(const char* linkId, const char* profileId, const char* name,
                                      std::string& outProfileId, std::string& outCardId) {
    uint64_t tx = 0, profile = 0;
    if (!parseDecimal(profileId, UINT32_MAX, profile) || !name || !*name)
        return LinkStatus::INVALID_PROFILE;
    pump();
    if (!parseDecimal(linkId, UINT64_MAX, tx)) return LinkStatus::LINK_EXPIRED;
    const auto profileNumber = static_cast<uint32_t>(profile);

    // Our own save for this link: still running, or finished and not yet reported.
    if (job_.running || job_.finished) {
        if (sameJob(tx, profileNumber, name)) {
            if (job_.running) return LinkStatus::PENDING;
            if (job_.status == LinkStatus::OK) {
                const ProfileState* state = host_.state();
                const Child* child = state ? childForTransaction(*state, tx) : nullptr;
                if (!child) return LinkStatus::PENDING;  // saved; the store has not published it yet
                job_.finished = false;
                session_.open = false;
                fill(*child, outProfileId, outCardId);
                return LinkStatus::OK;
            }
            job_.finished = false;
            return job_.status;
        }
        if (job_.running) return LinkStatus::BUSY;
        job_.finished = false;
    }

    if (!host_.ready()) return LinkStatus::INVALID_STATE;
    const ProfileState* state = host_.state();
    if (!state) return LinkStatus::BUSY;

    // Already committed, here or before a reconnect: same profile and name answer again,
    // anything else may not reuse the link.
    if (const Child* done = childForTransaction(*state, tx)) {
        if (done->id != profileNumber || strcmp(done->displayName, name) != 0)
            return LinkStatus::INVALID_PROFILE;
        session_.open = false;
        fill(*done, outProfileId, outCardId);
        return LinkStatus::OK;
    }

    if (!session_.open || session_.transactionId != tx) return LinkStatus::LINK_EXPIRED;
    if (host_.nowMs() - session_.startedMs >= kLinkTtlMs) {
        session_.open = false;
        return LinkStatus::LINK_EXPIRED;
    }
    uint8_t card = 0;
    bool mockCard = false;
    if (!presentCard(card, mockCard) || card != session_.card || mockCard != session_.mockCard)
        return LinkStatus::CARD_CHANGED;
    if (childForCard(*state, card)) return LinkStatus::CARD_IN_USE;
    for (const auto& child : state->children)
        if (child.id == profileNumber) return LinkStatus::INVALID_PROFILE;
    if (!hasFreeSlot(*state)) return LinkStatus::PROFILE_LIMIT;

    const profile_storage::LinkIdentity identity{state->robotId, state->generation, profileNumber, tx};
    if (!host_.queueCommit(identity, name, card)) return LinkStatus::BUSY;
    job_.running = true;
    job_.finished = false;
    job_.transactionId = tx;
    job_.profileId = profileNumber;
    job_.name = name;
    return LinkStatus::PENDING;
}

}  // namespace profiles
