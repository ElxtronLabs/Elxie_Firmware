#include "OfflineSyncSession.h"

namespace profiles {

SyncRead OfflineSyncSession::open(uint32_t epoch, uint32_t robotId) {
    close();
    if (!epoch) return SyncRead::InvalidCursor;
    const auto result = store_.syncHead(robotId, owner_);
    if (result == SyncRead::Ok) epoch_ = epoch;
    return result;
}

void OfflineSyncSession::close() {
    epoch_ = 0;
    owner_ = {};
    transferCounter_ = 0;
    nextPage_ = 0;
    transfer_ = {};
    snapshot_ = {};
    changes_ = {};
}

SyncRead OfflineSyncSession::check(uint32_t epoch) {
    if (!epoch || epoch != epoch_) return SyncRead::InvalidCursor;
    SyncCursor current;
    const auto result = store_.syncHead(owner_.robotId, current);
    if (result != SyncRead::Ok) return result;
    if (current.generation != owner_.generation) {
        close();
        return SyncRead::GenerationChanged;
    }
    return SyncRead::Ok;
}

SyncRead OfflineSyncSession::start(uint32_t epoch, const SyncCursor* after, SyncTransfer& out) {
    const auto cursor = after ? *after : SyncCursor{};
    out = {};
    const auto allowed = check(epoch);
    if (allowed != SyncRead::Ok) return allowed;
    if (transferCounter_ == UINT32_MAX) return SyncRead::InvalidCursor;

    transfer_ = {};
    nextPage_ = 0;
    snapshot_ = {};
    changes_ = {};
    SyncRead result = SyncRead::SnapshotRequired;
    if (after) {
        if (cursor.robotId != owner_.robotId) return SyncRead::InvalidCursor;
        result = store_.syncChanges(cursor, changes_);
    }
    if (result == SyncRead::SnapshotRequired) {
        result = store_.syncSnapshot(owner_.robotId, owner_.generation, snapshot_);
        if (result != SyncRead::Ok) return result;
        transfer_.snapshot = true;
        transfer_.cursor = snapshot_.cursor;
        transfer_.activeProfileId = snapshot_.activeProfileId;
        transfer_.childCount = snapshot_.childCount;
        transfer_.receiptCount = snapshot_.recentMissionCount;
    } else {
        if (result != SyncRead::Ok) return result;
        transfer_.cursor = changes_.through;
        transfer_.receiptCount = changes_.count;
    }
    const unsigned pages = transfer_.childCount + transfer_.receiptCount;
    transfer_.pageCount = pages ? static_cast<uint8_t>(pages) : 1;
    transfer_.id = ++transferCounter_;
    out = transfer_;
    return SyncRead::Ok;
}

SyncRead OfflineSyncSession::page(uint32_t epoch, uint32_t transferId, uint8_t index, SyncPage& out) {
    out = {};
    const auto allowed = check(epoch);
    if (allowed != SyncRead::Ok) return allowed;
    if (!transferId || transferId != transfer_.id || index >= transfer_.pageCount || index > nextPage_)
        return SyncRead::InvalidCursor;

    if (index < transfer_.childCount) {
        out.kind = SyncPage::Kind::Child;
        out.child = snapshot_.children[index];
    } else if (transfer_.receiptCount) {
        const auto receipt = index - transfer_.childCount;
        out.kind = SyncPage::Kind::Mission;
        out.mission = transfer_.snapshot ? snapshot_.recentMissions[receipt] : changes_.entries[receipt];
    }
    if (index == nextPage_) ++nextPage_;
    return SyncRead::Ok;
}

bool OfflineSyncSession::acknowledgeLocal(uint32_t epoch, uint32_t transferId, SyncCursor& received) {
    received = {};
    if (check(epoch) != SyncRead::Ok || !transferId || transferId != transfer_.id ||
        nextPage_ != transfer_.pageCount) return false;

    // The adapter calls this after the app confirms its local database transaction.
    // An acknowledgement cannot change the robot's journal or cloud watermark.
    received = transfer_.cursor;
    return true;
}

}  // namespace profiles
