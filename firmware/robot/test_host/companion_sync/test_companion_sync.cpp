// Host tests for the companion mission progress sync, against a fake profile store.
#include <cstdio>
#include <cstring>

#include "profiles/CompanionSync.h"

using namespace profiles;
using product::SyncStatus;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct FakeStore : SyncSource {
    SyncSnapshot snap;
    uint32_t robot = 77, generation = 5;
    uint64_t headRev = 10, cloud = 0;
    bool unavailable = false;
    MissionReceipt journal[kMissionJournalCapacity];
    uint8_t journalSize = 0;
    bool contiguous = true;  // false: a non-mission revision sits in the history
    CloudResult cloudResult = CloudResult::Confirmed;
    int cloudCalls = 0;
    uint64_t lastCloud = 0;

    FakeStore() {
        snap.childCount = 2;
        snap.children[0].profileId = 11;
        snap.children[1].profileId = 22;
        snap.activeProfileId = 11;
    }
    void star(unsigned child, uint8_t mission, uint8_t stars, uint8_t evidence, uint64_t revision) {
        snap.children[child].progress.bestStars[mission - 1] = stars;
        snap.children[child].evidence[mission - 1] = evidence;
        auto& r = journal[journalSize++];
        r = {};
        r.profileId = snap.children[child].profileId;
        r.missionId = static_cast<mission::MissionId>(mission);
        r.syncRevision = revision;
        headRev = revision;
    }
    bool robotId(uint32_t& id) override { id = robot; return true; }
    SyncRead headRead(SyncCursor& out) {
        out = {robot, generation, headRev};
        return unavailable ? SyncRead::Unavailable : SyncRead::Ok;
    }
    SyncRead head(uint32_t, SyncCursor& out) override { return headRead(out); }
    SyncRead changes(SyncCursor since, MissionChanges& out) override {
        out = {};
        if (!contiguous) return SyncRead::SnapshotRequired;
        for (unsigned i = 0; i < journalSize; ++i)
            if (journal[i].syncRevision > since.revision) out.entries[out.count++] = journal[i];
        out.through = {robot, generation, headRev};
        return SyncRead::Ok;
    }
    SyncRead snapshot(uint32_t, uint32_t, SyncSnapshot& out) override {
        out = snap;
        out.cursor = {robot, generation, headRev};
        return SyncRead::Ok;
    }
    CloudResult confirmCloud(SyncCursor c) override {
        ++cloudCalls;
        lastCloud = c.revision;
        if (cloudResult == CloudResult::Confirmed) cloud = c.revision;
        return cloudResult;
    }
    SyncRead cloudHead(uint32_t, SyncCursor& out) override { out = {robot, generation, cloud}; return SyncRead::Ok; }
};

static product::SyncManifest begin(CompanionSync& s, bool gen, uint64_t g, std::initializer_list<product::SyncCursorIn> c,
                                   SyncStatus expect = SyncStatus::OK) {
    product::SyncManifest m;
    product::SyncCursorIn cur[2];
    uint8_t n = 0;
    for (auto& x : c) cur[n++] = x;
    CHECK(s.begin(gen, g, cur, n, m) == expect);
    return m;
}

static void first_sync_is_snapshot_with_both_children() {
    FakeStore f;
    f.star(0, 1, 2, 5, 8);
    f.star(1, 1, 1, 1, 9);
    f.star(1, 4, 1, 1, 10);  // Legacy out-of-order result.
    CompanionSync s(f);
    auto m = begin(s, false, 0, {});
    CHECK(m.profileCount == 2 && m.throughRevision == 10 && m.generation == 5);
    CHECK(m.profiles[0].snapshot && m.profiles[0].recordCount == 1);
    CHECK(m.profiles[1].snapshot && m.profiles[1].recordCount == 2);
    CHECK(m.profiles[0].unlockedCount == 1 && m.profiles[0].unlockedAdventures[0] == 1);
    CHECK(m.profiles[1].unlockedCount == 1 && m.profiles[1].unlockedAdventures[0] == 1);
    product::SyncRecord r;
    CHECK(s.page(m.syncId, 11, 0, r) == SyncStatus::OK);
    CHECK(!strcmp(r.missionId, "1.1") && r.bestStars == 2 && r.completion && !r.anotherApproach && r.bonus);
    CHECK(s.page(m.syncId, 22, 0, r) == SyncStatus::OK && !strcmp(r.missionId, "1.1") && r.revision == 10);
    CHECK(s.page(m.syncId, 22, 1, r) == SyncStatus::OK && !strcmp(r.missionId, "1.4"));
    CHECK(s.finish(m.syncId) == SyncStatus::OK);
    f.star(1, 2, 1, 1, 11);
    f.star(1, 3, 1, 1, 12);
    m = begin(s, true, 5, {{11, 10}, {22, 10}});
    CHECK(m.profiles[0].unlockedCount == 1);
    CHECK(m.profiles[1].unlockedCount == 2 && m.profiles[1].unlockedAdventures[1] == 2);
}

static void one_child_and_empty_roster() {
    FakeStore f;
    f.snap.childCount = 1;
    CompanionSync s(f);
    auto m = begin(s, false, 0, {});
    CHECK(m.profileCount == 1 && m.profiles[0].recordCount == 0);
    f.snap.childCount = 0;
    m = begin(s, false, 0, {});
    CHECK(m.profileCount == 0);
    CHECK(s.finish(m.syncId) == SyncStatus::OK);
}

static void delta_after_cursor_with_latest_record_per_mission() {
    FakeStore f;
    f.star(0, 1, 1, 1, 6);
    f.star(0, 1, 2, 3, 8);  // the same mission again
    f.star(0, 2, 1, 1, 9);
    f.star(1, 1, 1, 1, 10);
    CompanionSync s(f);
    auto m = begin(s, true, 5, {{11, 6}, {22, 10}});
    CHECK(!m.profiles[0].snapshot && m.profiles[0].recordCount == 2);
    CHECK(!m.profiles[1].snapshot && m.profiles[1].recordCount == 0);
    product::SyncRecord r;
    CHECK(s.page(m.syncId, 11, 0, r) == SyncStatus::OK && !strcmp(r.missionId, "1.1") && r.revision == 8 &&
          r.bestStars == 2 && r.completion && r.anotherApproach);
    CHECK(s.finish(m.syncId) == SyncStatus::INVALID_STATE);  // child 11 still has a page
    CHECK(s.page(m.syncId, 11, 1, r) == SyncStatus::OK && !strcmp(r.missionId, "1.2") && r.revision == 9);
    CHECK(s.finish(m.syncId) == SyncStatus::OK);  // child 22 has no records
}

static void snapshot_when_generation_or_history_differs() {
    FakeStore f;
    f.star(0, 1, 1, 1, 6);
    CompanionSync s(f);
    auto m = begin(s, true, 4, {{11, 6}});  // older generation
    CHECK(m.profiles[0].snapshot && m.profiles[1].snapshot);
    m = begin(s, true, 5, {{11, 99}});  // cursor beyond the head
    CHECK(m.profiles[0].snapshot && m.profiles[1].snapshot);
    m = begin(s, true, 5, {{11, 6}});  // child 22 has no cursor
    CHECK(!m.profiles[0].snapshot && m.profiles[1].snapshot);
    f.contiguous = false;
    m = begin(s, true, 5, {{11, 6}, {22, 6}});
    CHECK(m.profiles[0].snapshot && m.profiles[1].snapshot);
}

static void begin_validation() {
    FakeStore f;
    CompanionSync s(f);
    begin(s, true, 5, {{11, 0}, {11, 1}}, SyncStatus::INVALID_PROFILE);  // duplicate
    begin(s, true, 5, {{33, 0}}, SyncStatus::INVALID_PROFILE);           // outside the roster
    begin(s, false, 0, {{11, 0}}, SyncStatus::INVALID_MESSAGE);          // cursor without generation
    f.unavailable = true;
    begin(s, false, 0, {}, SyncStatus::BUSY);
}

static void pages_ascending_idempotent_and_bounded() {
    FakeStore f;
    f.star(0, 1, 1, 1, 6);
    f.star(0, 2, 1, 1, 7);
    f.star(0, 3, 1, 1, 8);
    CompanionSync s(f);
    auto m = begin(s, false, 0, {});
    product::SyncRecord a, b;
    CHECK(s.page(m.syncId, 11, 1, a) == SyncStatus::INVALID_STATE);  // skipped ahead
    CHECK(s.page(m.syncId, 11, 0, a) == SyncStatus::OK);
    CHECK(s.page(m.syncId, 11, 0, b) == SyncStatus::OK && !strcmp(a.missionId, b.missionId) && a.revision == b.revision);
    CHECK(s.page(m.syncId, 11, 1, a) == SyncStatus::OK);
    CHECK(s.page(m.syncId, 11, 2, a) == SyncStatus::OK);
    CHECK(s.page(m.syncId, 11, 1, b) == SyncStatus::OK && !strcmp(b.missionId, "1.2"));  // retry after later pages
    CHECK(s.page(m.syncId, 11, 3, a) == SyncStatus::INVALID_MESSAGE);  // out of range
    CHECK(s.page(m.syncId, 22, 0, a) == SyncStatus::INVALID_MESSAGE);  // child 22 has zero records
    CHECK(s.page(m.syncId, 99, 0, a) == SyncStatus::INVALID_PROFILE);
    CHECK(s.page(m.syncId + 1, 11, 0, a) == SyncStatus::TRANSFER_EXPIRED);
}

static void paging_ignores_active_card_and_new_progress() {
    FakeStore f;
    f.star(0, 1, 1, 1, 6);
    f.star(1, 1, 3, 7, 7);
    CompanionSync s(f);
    auto m = begin(s, false, 0, {});
    f.snap.activeProfileId = 22;  // the physical card changed mid-transfer
    f.star(0, 2, 3, 7, 11);       // and the robot made progress
    product::SyncRecord r;
    CHECK(s.page(m.syncId, 22, 0, r) == SyncStatus::OK && r.bestStars == 3 && r.bonus);
    CHECK(s.page(m.syncId, 11, 0, r) == SyncStatus::OK && r.bestStars == 1);
    CHECK(s.page(m.syncId, 11, 1, r) == SyncStatus::INVALID_MESSAGE);  // the pinned transfer has one record
    CHECK(s.finish(m.syncId) == SyncStatus::OK);
}

static void finish_rules_and_expiry() {
    FakeStore f;
    f.star(0, 1, 1, 1, 6);
    CompanionSync s(f);
    auto m = begin(s, false, 0, {});
    CHECK(s.finish(m.syncId) == SyncStatus::INVALID_STATE);  // premature
    product::SyncRecord r;
    s.page(m.syncId, 11, 0, r);
    CHECK(s.finish(m.syncId) == SyncStatus::OK);
    CHECK(s.finish(m.syncId) == SyncStatus::OK);  // idempotent
    CHECK(s.finish(m.syncId + 5) == SyncStatus::TRANSFER_EXPIRED);
    auto m2 = begin(s, false, 0, {});
    CHECK(m2.syncId != m.syncId && s.finish(m.syncId) == SyncStatus::TRANSFER_EXPIRED);  // replaced
    f.generation = 6;  // reset / generation change
    CHECK(s.page(m2.syncId, 11, 0, r) == SyncStatus::TRANSFER_EXPIRED);
    auto m3 = begin(s, false, 0, {});
    s.connectionClosed();
    CHECK(s.finish(m3.syncId) == SyncStatus::TRANSFER_EXPIRED);
}

static void cloud_ack_is_per_child_monotonic_and_keeps_progress() {
    FakeStore f;
    f.star(0, 1, 2, 1, 6);
    f.star(1, 1, 1, 1, 10);
    CompanionSync s(f);
    uint64_t out = 0;
    CHECK(s.ackCloud(5, 11, 6, out) == SyncStatus::OK && out == 6);
    CHECK(f.cloudCalls == 0);  // child 22 has acknowledged nothing yet
    CHECK(s.ackCloud(5, 22, 8, out) == SyncStatus::OK && out == 8);
    CHECK(f.cloudCalls == 1 && f.lastCloud == 6 && f.cloud == 6);  // the lowest child
    CHECK(s.ackCloud(5, 11, 4, out) == SyncStatus::OK && out == 6);  // never moves back
    CHECK(s.ackCloud(5, 11, 10, out) == SyncStatus::OK && out == 10 && f.cloud == 8);
    CHECK(s.ackCloud(4, 11, 10, out) == SyncStatus::INVALID_STATE);   // generation
    CHECK(s.ackCloud(5, 99, 1, out) == SyncStatus::INVALID_PROFILE);
    CHECK(s.ackCloud(5, 11, 11, out) == SyncStatus::INVALID_STATE);   // beyond the robot
    auto m = begin(s, true, 5, {{11, 10}, {22, 10}});
    CHECK(m.profiles[0].snapshot == false && m.profiles[0].recordCount == 0);  // progress untouched
}

static void cloud_ack_failure_and_pending() {
    FakeStore f;
    f.snap.childCount = 1;
    f.star(0, 1, 1, 1, 6);
    CompanionSync s(f);
    uint64_t out = 0;
    f.cloudResult = CloudResult::Failed;
    CHECK(s.ackCloud(5, 11, 6, out) == SyncStatus::STORAGE_FAILURE);
    f.cloudResult = CloudResult::Pending;
    CHECK(s.ackCloud(5, 11, 6, out) == SyncStatus::OK && out == 6 && f.cloudCalls == 2);
    s.service();
    CHECK(f.cloudCalls == 3 && f.lastCloud == 6);
    f.cloudResult = CloudResult::Confirmed;
    s.service();
    CHECK(f.cloud == 6 && f.cloudCalls == 4);
    s.service();
    CHECK(f.cloudCalls == 4);  // settled
}

int main() {
    first_sync_is_snapshot_with_both_children();
    one_child_and_empty_roster();
    delta_after_cursor_with_latest_record_per_mission();
    snapshot_when_generation_or_history_differs();
    begin_validation();
    pages_ascending_idempotent_and_bounded();
    paging_ignores_active_card_and_new_progress();
    finish_rules_and_expiry();
    cloud_ack_is_per_child_monotonic_and_keeps_progress();
    cloud_ack_failure_and_pending();
    printf(failures ? "companion sync: %d FAILED\n" : "companion sync OK\n", failures);
    return failures ? 1 : 0;
}
