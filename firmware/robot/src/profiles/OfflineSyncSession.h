#pragma once

#include "MissionStore.h"

namespace profiles {

struct SyncTransfer {
    uint32_t id = 0;
    SyncCursor cursor{};
    bool snapshot = false;
    uint8_t childCount = 0;
    uint8_t receiptCount = 0;
    uint8_t pageCount = 0;
    uint32_t activeProfileId = 0;
};

struct SyncPage {
    enum class Kind { Empty, Child, Mission };
    Kind kind = Kind::Empty;
    SyncedChild child{};
    MissionReceipt mission{};
};

// An authorized app session owns this object on the activity thread. The adapter
// supplies a fresh epoch and calls close() on disconnect, expiry or revocation.
class OfflineSyncSession {
public:
    explicit OfflineSyncSession(MissionStore& store) : store_(store) {}

    SyncRead open(uint32_t epoch, uint32_t robotId);
    void close();
    SyncRead start(uint32_t epoch, const SyncCursor* after, SyncTransfer& transfer);
    SyncRead page(uint32_t epoch, uint32_t transferId, uint8_t index, SyncPage& out);
    bool acknowledgeLocal(uint32_t epoch, uint32_t transferId, SyncCursor& received);

private:
    SyncRead check(uint32_t epoch);

    MissionStore& store_;
    uint32_t epoch_ = 0;
    SyncCursor owner_{};
    uint32_t transferCounter_ = 0;
    uint8_t nextPage_ = 0;
    SyncTransfer transfer_{};
    SyncSnapshot snapshot_{};
    MissionChanges changes_{};
};

}  // namespace profiles
