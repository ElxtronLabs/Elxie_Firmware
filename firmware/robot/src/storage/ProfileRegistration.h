#pragma once

#include "ProfileBanks.h"

namespace profile_storage {

struct LinkIdentity {
    uint32_t robotId;
    uint32_t generation;
    uint32_t profileId;
    uint64_t transactionId;
};

struct ProfileGreeting {
    uint32_t profileId = 0;
    char displayName[profiles::kNameBytes + 1]{};
};

enum class LinkResult {
    Provisioned, PendingConfirmation, Registered, AlreadyRegistered, Rejected,
    Empty, Conflict, StorageError, RecoveryRequired
};

struct LinkReply {
    LinkResult result;
    ProfileGreeting greeting{};
};

// Internal storage-worker operation. The caller must verify parent authorization,
// then supply a fresh debounced card insertion from that registration window.
// confirm() requires backend confirmation for that exact pending association.
class ProfileRegistration {
public:
    ProfileRegistration(ProfileBanks& banks, uint32_t profileCardMask)
        : banks_(banks), profileCardMask_(profileCardMask) {}

    bool acceptsCard(uint8_t card) const;
    LinkResult pending(uint32_t robotId, uint32_t generation, profiles::PendingLink& out);
    LinkResult stage(const LinkIdentity& link, const char* displayName, uint8_t card);
    LinkReply confirm(const LinkIdentity& link, uint8_t confirmedCard);
    // Companion flow: validates and links in one durable save, replacing any stale pending
    // record. Either the whole child is saved or nothing is. Retrying a committed link with the
    // same profile, name and card returns AlreadyRegistered; any other reuse returns Conflict.
    LinkReply commit(const LinkIdentity& link, const char* displayName, uint8_t card);

private:
    LinkResult open(uint32_t robotId, uint32_t generation, profiles::ProfileState& state);
    LinkReply finish(profiles::ProfileState& state, const LinkIdentity& link, uint8_t card,
                     const profiles::PendingLink& pending);
    ProfileBanks& banks_;
    uint32_t profileCardMask_;
};

}  // namespace profile_storage
