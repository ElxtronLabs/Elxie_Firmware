#include "CompanionSync.h"

#include <string.h>

#include "../games/missions/Progression.h"

namespace profiles {

using product::SyncStatus;

namespace {

constexpr unsigned kAttempts = 3;

// Adventure 1 starts at mission 1, 2 at 5, 3 at 11, 4 at 16.
void missionName(uint8_t mission, char (&out)[8]) {
    static constexpr uint8_t first[] = {1, 5, 11, 16, 23};
    unsigned adventure = 1;
    while (mission >= first[adventure]) ++adventure;
    out[0] = static_cast<char>('0' + adventure);
    out[1] = '.';
    out[2] = static_cast<char>('0' + (mission - first[adventure - 1] + 1));
    out[3] = 0;
}

void unlocks(const mission::ProgressView& progress, product::SyncProfileInfo& out) {
    out.unlockedCount = 0;
    auto firstMission = mission::MissionId::M1_1;
    for (uint8_t adventure = 1; adventure <= 4; ++adventure) {
        if (mission::progression::unlocked(firstMission, progress.bestStars))
            out.unlockedAdventures[out.unlockedCount++] = adventure;
        firstMission = static_cast<mission::MissionId>(
            static_cast<uint8_t>(mission::progression::checkrideOf(adventure)) + 1);
    }
}

bool inRoster(const SyncSnapshot& snap, uint32_t profileId) {
    for (uint8_t i = 0; i < snap.childCount; ++i)
        if (snap.children[i].profileId == profileId) return true;
    return false;
}

}  // namespace

bool CompanionSync::ready() {
    uint32_t robot;
    SyncCursor head;
    return source_.robotId(robot) && source_.head(robot, head) == SyncRead::Ok;
}

SyncStatus CompanionSync::current(uint32_t syncId, uint32_t robotId) {
    if (!transfer_.active || !syncId || syncId != transfer_.id) return SyncStatus::TRANSFER_EXPIRED;
    SyncCursor head;
    const auto status = source_.head(robotId, head);
    if (status == SyncRead::Unavailable) return SyncStatus::BUSY;
    if (status != SyncRead::Ok || head.generation != transfer_.generation) {
        transfer_.active = false;
        return SyncStatus::TRANSFER_EXPIRED;
    }
    return SyncStatus::OK;
}

CompanionSync::Built CompanionSync::build(uint32_t robotId, const SyncCursor& head, const SyncSnapshot& snap,
                                          bool useCursors, const product::SyncCursorIn* cursors,
                                          uint8_t cursorCount, Transfer& out) {
    out = {};
    out.generation = head.generation;
    out.childCount = snap.childCount;
    for (uint8_t c = 0; c < snap.childCount; ++c) {
        const SyncedChild& now = snap.children[c];
        Child& child = out.children[c];
        child.id = now.profileId;

        const product::SyncCursorIn* cursor = nullptr;
        for (uint8_t i = 0; i < cursorCount; ++i)
            if (cursors[i].profileId == child.id) cursor = &cursors[i];

        MissionChanges changes;
        bool delta = false;
        if (useCursors && cursor && cursor->revision <= head.revision) {
            const auto result = source_.changes({robotId, head.generation, cursor->revision}, changes);
            if (result == SyncRead::Unavailable) return Built::Busy;
            if (result == SyncRead::Ok) {
                if (changes.through.revision != head.revision) return Built::Retry;
                delta = true;
            } else if (result == SyncRead::GenerationChanged) {
                return Built::Retry;
            }  // SnapshotRequired / InvalidCursor: a full view of this child
        }

        child.snapshot = !delta;
        if (delta) {
            // Latest change per mission, oldest first. The record carries the full current marks.
            for (uint8_t i = 0; i < changes.count; ++i) {
                const MissionReceipt& entry = changes.entries[i];
                const auto m = static_cast<uint8_t>(entry.missionId);
                if (entry.profileId != child.id || m < 1 || m > mission::MISSION_COUNT) continue;
                uint8_t at = 0;
                while (at < child.count && child.records[at].mission != m) ++at;
                if (at < child.count) {
                    for (uint8_t k = at; k + 1 < child.count; ++k) child.records[k] = child.records[k + 1];
                    --child.count;
                }
                child.records[child.count++] = {m, entry.syncRevision, now.progress.bestStars[m - 1],
                                                static_cast<uint8_t>(now.evidence[m - 1])};
            }
        } else {
            for (uint8_t m = 1; m <= mission::MISSION_COUNT; ++m) {
                if (!now.progress.bestStars[m - 1] && !now.evidence[m - 1]) continue;
                child.records[child.count++] = {m, head.revision, now.progress.bestStars[m - 1],
                                                static_cast<uint8_t>(now.evidence[m - 1])};
            }
        }
    }
    return Built::Done;
}

SyncStatus CompanionSync::begin(bool hasGeneration, uint64_t generation, const product::SyncCursorIn* cursors,
                                uint8_t cursorCount, product::SyncManifest& out) {
    out = {};
    if (cursorCount > kChildSlots || (cursorCount && (!hasGeneration || !cursors)))
        return SyncStatus::INVALID_MESSAGE;
    uint32_t robot;
    if (!source_.robotId(robot)) return SyncStatus::INVALID_STATE;

    for (unsigned attempt = 0; attempt < kAttempts; ++attempt) {
        SyncCursor head;
        const auto status = source_.head(robot, head);
        if (status == SyncRead::Unavailable) return SyncStatus::BUSY;
        if (status != SyncRead::Ok) return SyncStatus::INVALID_STATE;
        SyncSnapshot snap;
        if (source_.snapshot(robot, head.generation, snap) != SyncRead::Ok || snap.cursor.revision != head.revision)
            continue;  // the store published newer progress between the two reads

        // Duplicates and profiles outside the roster are refused even when a snapshot is coming.
        for (uint8_t i = 0; i < cursorCount; ++i) {
            if (!inRoster(snap, cursors[i].profileId)) return SyncStatus::INVALID_PROFILE;
            for (uint8_t j = 0; j < i; ++j)
                if (cursors[j].profileId == cursors[i].profileId) return SyncStatus::INVALID_PROFILE;
        }

        Transfer next;
        const bool sameGeneration = hasGeneration && generation == head.generation;
        const auto built = build(robot, head, snap, sameGeneration, cursors, cursorCount, next);
        if (built == Built::Busy) return SyncStatus::BUSY;
        if (built == Built::Retry) continue;

        if (++counter_ == 0) counter_ = 1;
        next.active = true;
        next.id = counter_;
        transfer_ = next;

        out.syncId = next.id;
        out.generation = head.generation;
        out.throughRevision = head.revision;
        out.profileCount = next.childCount;
        for (uint8_t c = 0; c < next.childCount; ++c) {
            auto& info = out.profiles[c];
            info.profileId = next.children[c].id;
            info.snapshot = next.children[c].snapshot;
            info.recordCount = next.children[c].count;
            unlocks(snap.children[c].progress, info);
        }
        return SyncStatus::OK;
    }
    return SyncStatus::BUSY;
}

SyncStatus CompanionSync::page(uint32_t syncId, uint32_t profileId, uint32_t index, product::SyncRecord& out) {
    out = {};
    uint32_t robot;
    if (!source_.robotId(robot)) return SyncStatus::TRANSFER_EXPIRED;
    const auto live = current(syncId, robot);
    if (live != SyncStatus::OK) return live;

    Child* child = nullptr;
    for (uint8_t c = 0; c < transfer_.childCount; ++c)
        if (transfer_.children[c].id == profileId) child = &transfer_.children[c];
    if (!profileId || !child) return SyncStatus::INVALID_PROFILE;
    if (index >= child->count) return SyncStatus::INVALID_MESSAGE;
    if (index > child->next) return SyncStatus::INVALID_STATE;

    const Record& record = child->records[index];
    missionName(record.mission, out.missionId);
    out.revision = record.revision;
    out.bestStars = record.stars;
    out.completion = record.evidence & 1;
    out.anotherApproach = record.evidence & 2;
    out.bonus = record.evidence & 4;
    if (index == child->next) ++child->next;
    return SyncStatus::OK;
}

SyncStatus CompanionSync::finish(uint32_t syncId) {
    uint32_t robot;
    if (!source_.robotId(robot)) return SyncStatus::TRANSFER_EXPIRED;
    const auto live = current(syncId, robot);
    if (live != SyncStatus::OK) return live;
    if (!transfer_.finished) {
        for (uint8_t c = 0; c < transfer_.childCount; ++c)
            if (transfer_.children[c].next != transfer_.children[c].count) return SyncStatus::INVALID_STATE;
        transfer_.finished = true;
    }
    return SyncStatus::OK;
}

CompanionSync::Ack& CompanionSync::ackFor(uint32_t generation, uint32_t profileId, const SyncSnapshot& roster) {
    for (auto& ack : acks_)
        if (ack.profileId && (ack.generation != generation || !inRoster(roster, ack.profileId))) ack = {};
    for (auto& ack : acks_)
        if (ack.profileId == profileId) return ack;
    for (auto& ack : acks_)
        if (!ack.profileId) {
            ack = {profileId, generation, 0};
            return ack;
        }
    return acks_[0];  // unreachable: the roster never holds more profiles than there are slots
}

SyncStatus CompanionSync::settleDurable(uint32_t robotId, const SyncCursor& head, const SyncSnapshot& roster,
                                        bool startNew) {
    if (durablePending_ && durableTarget_.generation != head.generation) durablePending_ = false;
    if (!durablePending_) {
        if (!startNew) return SyncStatus::OK;
        uint64_t lowest = UINT64_MAX;
        for (uint8_t c = 0; c < roster.childCount; ++c) {
            uint64_t acked = 0;
            for (const auto& ack : acks_)
                if (ack.profileId == roster.children[c].profileId && ack.generation == head.generation)
                    acked = ack.revision;
            if (acked < lowest) lowest = acked;
        }
        SyncCursor saved;
        if (lowest == UINT64_MAX || !lowest || source_.cloudHead(robotId, saved) != SyncRead::Ok ||
            lowest <= saved.revision) return SyncStatus::OK;
        durableTarget_ = {robotId, head.generation, lowest};
    }
    switch (source_.confirmCloud(durableTarget_)) {
        case CloudResult::Confirmed:
        case CloudResult::AlreadyConfirmed:
            durablePending_ = false;
            return SyncStatus::OK;
        case CloudResult::Pending:
        case CloudResult::Busy:
            durablePending_ = true;  // the acknowledgement stands; service() finishes the save
            return SyncStatus::OK;
        case CloudResult::Rejected:
            durablePending_ = false;
            return SyncStatus::INVALID_STATE;
        default:
            durablePending_ = false;
            return SyncStatus::STORAGE_FAILURE;
    }
}

void CompanionSync::service() {
    if (!durablePending_) return;
    uint32_t robot;
    SyncCursor head;
    SyncSnapshot roster;
    if (!source_.robotId(robot) || source_.head(robot, head) != SyncRead::Ok ||
        source_.snapshot(robot, head.generation, roster) != SyncRead::Ok) return;
    settleDurable(robot, head, roster, false);
}

SyncStatus CompanionSync::ackCloud(uint64_t generation, uint32_t profileId, uint64_t throughRevision,
                                   uint64_t& outThrough) {
    outThrough = 0;
    uint32_t robot;
    if (!source_.robotId(robot)) return SyncStatus::INVALID_STATE;
    SyncCursor head;
    const auto status = source_.head(robot, head);
    if (status == SyncRead::Unavailable) return SyncStatus::BUSY;
    if (status != SyncRead::Ok || generation != head.generation) return SyncStatus::INVALID_STATE;
    SyncSnapshot roster;
    if (source_.snapshot(robot, head.generation, roster) != SyncRead::Ok) return SyncStatus::BUSY;
    if (!profileId || !inRoster(roster, profileId)) return SyncStatus::INVALID_PROFILE;
    // Only revisions the robot has actually reached can be confirmed.
    if (throughRevision > head.revision) return SyncStatus::INVALID_STATE;

    Ack& ack = ackFor(head.generation, profileId, roster);
    const uint64_t before = ack.revision;
    if (throughRevision > ack.revision) ack.revision = throughRevision;
    const auto saved = settleDurable(robot, head, roster, true);
    if (saved != SyncStatus::OK) {
        ack.revision = before;
        return saved;
    }
    outThrough = ack.revision;
    return SyncStatus::OK;
}

}  // namespace profiles
