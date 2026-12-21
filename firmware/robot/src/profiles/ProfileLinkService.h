#pragma once

#include <stdint.h>
#include <string>

#include "../communication/ProductProtocol.h"
#include "../storage/ProfileRegistration.h"

namespace profiles {

// Explicit development opt-in only. Card IDs use the existing numeric pattern space.
// Example: -DELXIE_DEV_BUILD=1 -DELXIE_DEV_MOCK_CARD_ID=31
// Never set these in release builds. The standalone sync fixture does not use this path.
#ifndef ELXIE_DEV_MOCK_CARD_ID
#define ELXIE_DEV_MOCK_CARD_ID -1
#endif
#if ELXIE_DEV_MOCK_CARD_ID != -1 && !defined(ELXIE_SYNC_FIXTURE) && !defined(ELXIE_SIM_PROFILES)
#if !defined(ELXIE_DEV_BUILD) || !ELXIE_DEV_BUILD
#error "ELXIE_DEV_MOCK_CARD_ID requires explicit ELXIE_DEV_BUILD=1; disable it for release"
#endif
static_assert(ELXIE_DEV_MOCK_CARD_ID == 0 ||
              (ELXIE_DEV_MOCK_CARD_ID >= 12 && ELXIE_DEV_MOCK_CARD_ID < 32),
              "Mock card must be 0 or 12..31; Blocks card patterns are reserved");
inline constexpr bool kDevMockCardEnabled = true;
inline constexpr uint8_t kDevMockCard = ELXIE_DEV_MOCK_CARD_ID;
#else
inline constexpr bool kDevMockCardEnabled = false;
inline constexpr uint8_t kDevMockCard = 0;
#endif

inline constexpr uint32_t linkCardMask(uint32_t physicalMask) {
    return physicalMask | (kDevMockCardEnabled ? (uint32_t{1} << kDevMockCard) : 0u);
}

// What the link service needs from the robot. Every call is made from the main loop.
class LinkHost {
public:
    virtual ~LinkHost() = default;
    // Profile storage is loaded and the card reader can identify profile cards.
    virtual bool ready() = 0;
    // Committed profile state. Null while a storage job is running or storage is not ready.
    virtual const ProfileState* state() = 0;
    // The valid profile card that is in the slot right now. False when the slot is empty,
    // unreadable, or holds a card that is not a profile card.
    virtual bool presentCard(uint8_t& card) = 0;
    // False also for unreadable/occupied slots; only a confirmed empty slot can mock.
    virtual bool slotEmpty() { return false; }
    virtual bool queueCommit(const profile_storage::LinkIdentity& link, const char* name, uint8_t card) = 0;
    virtual bool takeResult(profile_storage::LinkResult& result) = 0;
    virtual uint64_t randomId() = 0;
    virtual uint32_t nowMs() = 0;
};

// profile.beginLink / profile.link on the robot. The link id is the decimal transaction id, which
// is stored with the child, so a committed link can be recognised again after a reconnect.
// An uncommitted link lives only in RAM and ends with the connection or after kLinkTtlMs.
class ProfileLinkService final : public product::LinkPort {
public:
    static constexpr uint32_t kLinkTtlMs = 5u * 60u * 1000u;

    explicit ProfileLinkService(LinkHost& host) : host_(host) {}

    // Every loop pass, so a save that outlives its connection is still collected.
    void service() { pump(); }

    bool ready() override { return host_.ready(); }
    product::LinkStatus begin(std::string& linkId, std::string& cardId) override;
    product::LinkStatus commit(const char* linkId, const char* profileId, const char* name,
                               std::string& outProfileId, std::string& outCardId) override;
    void connectionClosed() override { session_.open = false; }

private:
    struct Session {
        bool open = false;
        uint64_t transactionId = 0;
        uint8_t card = 0;
        uint32_t startedMs = 0;
        bool mockCard = false;
    };
    struct Job {
        bool running = false;
        bool finished = false;
        uint64_t transactionId = 0;
        uint32_t profileId = 0;
        std::string name;
        product::LinkStatus status = product::LinkStatus::STORAGE_FAILURE;
    };

    void pump();
    bool presentCard(uint8_t& card, bool& mockCard);
    bool sameJob(uint64_t tx, uint32_t profileId, const char* name) const;
    static void fill(const Child& child, std::string& profileId, std::string& cardId);

    LinkHost& host_;
    Session session_;
    Job job_;
};

}  // namespace profiles
