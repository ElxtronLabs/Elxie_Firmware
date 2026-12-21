#pragma once

#ifdef ELXIE_SYNC_FIXTURE
#include "FixtureData.h"
#include "../profiles/CompanionSync.h"
#include "../profiles/MissionStore.h"
#include "../profiles/ProfileLinkService.h"

namespace fixture {

// Lab-only adapter: real services and durable storage, virtual reader, no motor HAL.
// No backend authorization is asserted by this synthetic fixture.
class FixtureCompanion final : public product::Api {
    class LinkHost final : public profiles::LinkHost {
    public:
        explicit LinkHost(FixtureCompanion& owner) : owner_(owner) {}
        bool ready() override { return owner_.enabled_ && owner_.store_.linkReady(); }
        const profiles::ProfileState* state() override { return owner_.store_.stateView(); }
        bool presentCard(uint8_t& card) override {
            if (owner_.card_ < 0) return false;
            card = static_cast<uint8_t>(owner_.card_);
            return true;
        }
        bool slotEmpty() override { return owner_.card_ == -1; }
        bool queueCommit(const profile_storage::LinkIdentity& link, const char* name, uint8_t card) override {
            return owner_.store_.commitLink(link, name, card);
        }
        bool takeResult(profile_storage::LinkResult& result) override { return owner_.store_.takeLinkResult(result); }
        uint64_t randomId() override { return owner_.random_(); }
        uint32_t nowMs() override { return owner_.now_; }
    private:
        FixtureCompanion& owner_;
    };

    class SyncSource final : public profiles::SyncSource {
    public:
        explicit SyncSource(FixtureCompanion& owner) : owner_(owner) {}
        bool robotId(uint32_t& id) override {
            const auto c = owner_.companion();
            id = c.robotId;
            return c.available;
        }
        profiles::SyncRead head(uint32_t robot, profiles::SyncCursor& out) override {
            return owner_.store_.syncHead(robot, out);
        }
        profiles::SyncRead changes(profiles::SyncCursor since, profiles::MissionChanges& out) override {
            return owner_.store_.syncChanges(since, out);
        }
        profiles::SyncRead snapshot(uint32_t robot, uint32_t generation, profiles::SyncSnapshot& out) override {
            return owner_.store_.syncSnapshot(robot, generation, out);
        }
        profiles::CloudResult confirmCloud(profiles::SyncCursor cursor) override {
            using Ack = profiles::MissionStore::CloudAck;
            switch (owner_.store_.confirmCloudSync(cursor)) {
            case Ack::Confirmed: return profiles::CloudResult::Confirmed;
            case Ack::AlreadyConfirmed: return profiles::CloudResult::AlreadyConfirmed;
            case Ack::Pending: return profiles::CloudResult::Pending;
            case Ack::Busy: return profiles::CloudResult::Busy;
            case Ack::Rejected: return profiles::CloudResult::Rejected;
            default: return profiles::CloudResult::Failed;
            }
        }
        profiles::SyncRead cloudHead(uint32_t robot, profiles::SyncCursor& out) override {
            return owner_.store_.syncCloudHead(robot, out);
        }
    private:
        FixtureCompanion& owner_;
    };

public:
    FixtureCompanion(profiles::MissionStore& store, uint64_t (*random)())
        : store_(store), random_(random), host_(*this), source_(*this), link_(host_), sync_(source_) {}
    void enable(bool ready) { enabled_ = ready; }
    void setTime(uint32_t now) { now_ = now; }
    // -1 = empty, -2 = unreadable. Removing a card retains the last committed selection.
    bool insertCard(int8_t card) {
        if (!enabled_ || (card != -1 && card != -2 &&
            (card < 0 || card >= 32 || !(kCardMask & (uint32_t{1} << card))))) return false;
        card_ = card;
        cardPending_ = card >= 0 && store_.linkedProfileForCard(static_cast<uint8_t>(card)) != 0;
        return true;
    }
    void service(product::Protocol& protocol, uint32_t now) {
        now_ = now;
        if (!enabled_) return;
        link_.service();
        sync_.service();
        profiles::MissionStore::Selection result;
        if (store_.takeSelectionResult(result)) {
            if (result == profiles::MissionStore::Selection::Selected)
                protocol.notifyProfileChanged(companion());
        }
        if (cardPending_) {
            const auto selection = store_.selectLinkedCard(static_cast<uint8_t>(card_));
            if (selection != profiles::MissionStore::Selection::Busy) cardPending_ = false;
        }
    }

    const char* firmwareVersion() override { return "fixture-sync-2"; }
    const char* deviceName() override { return kDeviceName; }
    product::State state() override { return {}; } // synthetic 0% battery; remote absent
    product::Companion companion() override {
        product::Companion out;
        out.available = enabled_ && store_.companionSelection(
            out.robotId, out.generation, out.selectionRevision, out.activeProfileId);
        return out;
    }
    product::LinkPort* linkPort() override { return enabled_ ? &link_ : nullptr; }
    product::SyncPort* syncPort() override { return enabled_ ? &sync_ : nullptr; }
    product::Err startFreeRide(product::Activity&) override { return product::Err::CONTROL_DENIED; }
    product::Err stopFreeRide(product::Activity&) override { return product::Err::CONTROL_DENIED; }
    product::Err acquireControl(product::AcquireResult&) override { return product::Err::CONTROL_DENIED; }
    product::Err releaseControl(uint16_t, product::Owner&, product::Activity&) override { return product::Err::CONTROL_DENIED; }
    void drive(uint16_t, uint16_t, int16_t, int16_t) override {}
    void stop() override {}
    product::Err honk(uint16_t) override { return product::Err::CONTROL_DENIED; }
    product::Err setLedColor(uint8_t, uint8_t, uint8_t) override { return product::Err::CONTROL_DENIED; }
    product::SensorSample sensors() override { return {}; }

private:
    profiles::MissionStore& store_;
    uint64_t (*random_)();
    bool enabled_ = false;
    int8_t card_ = -1;
    bool cardPending_ = false;
    uint32_t now_ = 0;
    LinkHost host_;
    SyncSource source_;
    profiles::ProfileLinkService link_;
    profiles::CompanionSync sync_;
};
} // namespace fixture
#endif
