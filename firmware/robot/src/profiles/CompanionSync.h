#pragma once

#include <stdint.h>

#include "../communication/ProductProtocol.h"
#include "ProfileSync.h"

namespace profiles {

enum class CloudResult : uint8_t { Confirmed, AlreadyConfirmed, Pending, Busy, Rejected, Failed };

// What the sync needs from the profile store. Every call is made from the main loop.
class SyncSource {
public:
    virtual ~SyncSource() = default;
    virtual bool robotId(uint32_t& id) = 0;
    virtual SyncRead head(uint32_t robotId, SyncCursor& out) = 0;
    virtual SyncRead changes(SyncCursor since, MissionChanges& out) = 0;
    virtual SyncRead snapshot(uint32_t robotId, uint32_t generation, SyncSnapshot& out) = 0;
    // Durable, device-wide watermark. Repeat the same cursor until it leaves Pending.
    virtual CloudResult confirmCloud(SyncCursor cursor) = 0;
    virtual SyncRead cloudHead(uint32_t robotId, SyncCursor& out) = 0;
};

// sync.begin / sync.page / sync.finish / sync.ackCloud on the robot. One transfer at a time, pinned
// when it begins: later progress or an active-card switch never changes what a transfer serves.
// Per-child cloud acknowledgements are kept in RAM and re-sent by the app after a reconnect. The
// durable device-wide watermark only advances to the lowest acknowledgement of the linked children,
// so it never claims progress the backend did not confirm for a child.
class CompanionSync final : public product::SyncPort {
public:
    static constexpr unsigned kMaxRecords = mission::MISSION_COUNT;

    explicit CompanionSync(SyncSource& source) : source_(source) {}

    // Every loop pass: settles a durable cloud acknowledgement that was still saving.
    void service();

    bool ready() override;
    product::SyncStatus begin(bool hasGeneration, uint64_t generation, const product::SyncCursorIn* cursors,
                              uint8_t cursorCount, product::SyncManifest& out) override;
    product::SyncStatus page(uint32_t syncId, uint32_t profileId, uint32_t index, product::SyncRecord& out) override;
    product::SyncStatus finish(uint32_t syncId) override;
    product::SyncStatus ackCloud(uint64_t generation, uint32_t profileId, uint64_t throughRevision,
                                 uint64_t& outThrough) override;
    void connectionClosed() override { transfer_.active = false; }

private:
    struct Record {
        uint8_t mission = 0;  // 1..22
        uint64_t revision = 0;
        uint8_t stars = 0;
        uint8_t evidence = 0;
    };
    struct Child {
        uint32_t id = 0;
        bool snapshot = false;
        uint8_t count = 0;
        uint8_t next = 0;  // lowest index not served yet
        Record records[kMaxRecords]{};
    };
    struct Transfer {
        bool active = false;
        bool finished = false;
        uint32_t id = 0;
        uint32_t generation = 0;
        uint8_t childCount = 0;
        Child children[kChildSlots]{};
    };
    struct Ack {
        uint32_t profileId = 0;
        uint32_t generation = 0;
        uint64_t revision = 0;
    };

    enum class Built { Done, Retry, Busy, BadProfile };
    Built build(uint32_t robotId, const SyncCursor& head, const SyncSnapshot& snap, bool useCursors,
                const product::SyncCursorIn* cursors, uint8_t cursorCount, Transfer& out);
    // The transfer, or an error when it is gone or its generation changed.
    product::SyncStatus current(uint32_t syncId, uint32_t robotId);
    Ack& ackFor(uint32_t generation, uint32_t profileId, const SyncSnapshot& roster);
    // Saves the lowest per-child acknowledgement as the durable watermark. startNew false only
    // continues a save that is already running.
    product::SyncStatus settleDurable(uint32_t robotId, const SyncCursor& head, const SyncSnapshot& roster, bool startNew);

    SyncSource& source_;
    uint32_t counter_ = 0;
    Transfer transfer_{};
    Ack acks_[kChildSlots]{};
    // The durable watermark being saved. Repeated unchanged until it settles.
    bool durablePending_ = false;
    SyncCursor durableTarget_{};
};

}  // namespace profiles
