// Host tests for the link service: a fake host stands in for the card slot and the profile store.
#include "profiles/ProfileLinkService.h"

#include <cstdio>
#include <cstring>

using namespace profiles;
using product::LinkStatus;
using profile_storage::LinkResult;

#ifndef EXPECT_DEV_MOCK_CARD
#define EXPECT_DEV_MOCK_CARD 0
#endif
static_assert(kDevMockCardEnabled == (EXPECT_DEV_MOCK_CARD != 0),
              "Mock card enablement must match the requested host-test configuration");

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct FakeHost : LinkHost
{
    ProfileState st;
    bool isReady = true, storeBusy = false, cardIn = true, queueRefuses = false;
    bool occupiedUnreadable = false;
    uint8_t card = 7;
    uint32_t now = 1000;
    uint64_t nextRandom = 1001;
    int queued = 0;
    bool jobQueued = false;
    profile_storage::LinkIdentity job{};
    char jobName[kNameBytes + 1]{};
    uint8_t jobCard = 0;
    LinkResult nextResult = LinkResult::Registered;
    bool resultReady = false;

    FakeHost() { st.robotId = 1; st.generation = 2; }
    bool ready() override { return isReady; }
    const ProfileState *state() override { return storeBusy || jobQueued ? nullptr : &st; }
    bool presentCard(uint8_t &c) override { if (!cardIn) return false; c = card; return true; }
    bool slotEmpty() override { return !cardIn && !occupiedUnreadable; }
    bool queueCommit(const profile_storage::LinkIdentity &l, const char *n, uint8_t c) override
    {
        if (queueRefuses || jobQueued) return false;
        job = l; strcpy(jobName, n); jobCard = c; jobQueued = true; queued++; return true;
    }
    bool takeResult(LinkResult &r) override { if (!resultReady) return false; r = nextResult; resultReady = false; return true; }
    uint64_t randomId() override { return nextRandom++; }
    uint32_t nowMs() override { return now; }

    // The storage worker finishes: a successful save publishes the child, a failed one changes nothing.
    void finish(LinkResult r)
    {
        if (!jobQueued) return;
        if (r == LinkResult::Registered)
            for (auto &c : st.children)
                if (!c.id)
                {
                    c.id = job.profileId; c.card = jobCard; c.linkTransactionId = job.transactionId;
                    strcpy(c.displayName, jobName);
                    if (!st.activeId) st.activeId = c.id;
                    break;
                }
        jobQueued = false; nextResult = r; resultReady = true;
    }
    int children() const { int n = 0; for (auto &c : st.children) n += c.id != 0; return n; }
    void addChild(uint32_t id, uint8_t cardNo, uint64_t tx = 0, const char *name = "Kid")
    {
        for (auto &c : st.children)
            if (!c.id) { c.id = id; c.card = cardNo; c.linkTransactionId = tx; strcpy(c.displayName, name); return; }
    }
};

struct Rig
{
    FakeHost host;
    ProfileLinkService svc{host};
    std::string link, cardId, pid, cid;
    LinkStatus begin() { return svc.begin(link, cardId); }
    LinkStatus commit(const char *profile = "91", const char *name = "Mia")
    {
        return svc.commit(link.c_str(), profile, name, pid, cid);
    }
    // begin + commit + worker completes + poll
    LinkStatus linkOk(const char *profile = "91", const char *name = "Mia")
    {
        if (begin() != LinkStatus::OK) return LinkStatus::INVALID_STATE;
        if (commit(profile, name) != LinkStatus::PENDING) return LinkStatus::INVALID_STATE;
        host.finish(LinkResult::Registered);
        return commit(profile, name);
    }
};

static void begin_happy_and_retry()
{
    Rig t;
    CHECK(t.begin() == LinkStatus::OK);
    CHECK(t.link == "1001" && t.cardId == "7");
    const std::string first = t.link;
    t.host.now += 5000;
    CHECK(t.begin() == LinkStatus::OK && t.link == first && t.cardId == "7");  // same pending link
    // Another card cannot replace a live pending link.
    t.host.card = 9;
    CHECK(t.begin() == LinkStatus::BUSY && t.link == first);
    t.host.now += ProfileLinkService::kLinkTtlMs;
    CHECK(t.begin() == LinkStatus::OK && t.link != first && t.cardId == "9");
    t.host.card = 7;
    std::string cur = t.link;
    t.link = first;
    CHECK(t.commit() == LinkStatus::LINK_EXPIRED);
    t.link = cur;
}

static void begin_errors()
{
    Rig t;
    t.host.isReady = false;
    CHECK(t.begin() == LinkStatus::INVALID_STATE);
    t.host.isReady = true;
    t.host.cardIn = false;
    CHECK(t.begin() == (kDevMockCardEnabled ? LinkStatus::OK : LinkStatus::CARD_NOT_PRESENT));
    t.host.cardIn = true;
    t.host.storeBusy = true;
    CHECK(t.begin() == LinkStatus::BUSY);
    t.host.storeBusy = false;
    t.host.addChild(50, 7);
    CHECK(t.begin() == LinkStatus::CARD_IN_USE);
    t.host.card = 8;
    t.host.addChild(51, 9);
    CHECK(t.begin() == LinkStatus::PROFILE_LIMIT);                 // two children: no room
    // CARD_IN_USE wins over PROFILE_LIMIT for an allocated card.
    t.host.card = 9;
    CHECK(t.begin() == LinkStatus::CARD_IN_USE);
    // A save already running is a different pending operation.
    Rig u;
    CHECK(u.begin() == LinkStatus::OK && u.commit() == LinkStatus::PENDING);
    std::string l, c;
    CHECK(u.svc.begin(l, c) == LinkStatus::BUSY);
}

static void commit_happy_pending_then_committed()
{
    Rig t;
    CHECK(t.begin() == LinkStatus::OK);
    CHECK(t.commit() == LinkStatus::PENDING);
    CHECK(t.host.queued == 1 && t.host.children() == 0);           // nothing enabled before the save
    CHECK(t.commit() == LinkStatus::PENDING && t.host.queued == 1); // retry while saving: same job
    t.host.finish(LinkResult::Registered);
    t.host.storeBusy = true;                                       // saved, store still reserving ids
    CHECK(t.commit() == LinkStatus::PENDING);
    t.host.storeBusy = false;
    CHECK(t.commit() == LinkStatus::OK && t.pid == "91" && t.cid == "7");
    CHECK(t.host.children() == 1 && t.host.st.children[0].linkTransactionId == 1001);
    // Retry of the committed link answers again without a second save.
    CHECK(t.commit() == LinkStatus::OK && t.pid == "91" && t.host.queued == 1);
    CHECK(strcmp(t.host.st.children[0].displayName, "Mia") == 0);
}

static void committed_retry_survives_reconnect_and_rejects_reuse()
{
    Rig t;
    CHECK(t.linkOk() == LinkStatus::OK);
    t.svc.connectionClosed();
    CHECK(t.commit() == LinkStatus::OK && t.pid == "91" && t.cid == "7");   // lost reply, retried
    CHECK(t.commit("92", "Mia") == LinkStatus::INVALID_PROFILE);
    CHECK(t.commit("91", "Leo") == LinkStatus::INVALID_PROFILE);
    CHECK(t.host.queued == 1 && t.host.children() == 1);

    // Even a brand new service (reboot) recognises the stored link.
    ProfileLinkService fresh(t.host);
    std::string p, c;
    CHECK(fresh.commit(t.link.c_str(), "91", "Mia", p, c) == LinkStatus::OK && p == "91");
    CHECK(fresh.commit(t.link.c_str(), "91", "Zed", p, c) == LinkStatus::INVALID_PROFILE);
}

static void save_finishing_after_disconnect_is_collected()
{
    Rig t;
    CHECK(t.begin() == LinkStatus::OK && t.commit() == LinkStatus::PENDING);
    t.svc.connectionClosed();
    t.host.finish(LinkResult::Registered);
    t.svc.service();                                              // main loop collects the result
    CHECK(!t.host.resultReady);
    CHECK(t.commit() == LinkStatus::OK && t.pid == "91");
    Rig u;                                                         // still saving at reconnect
    CHECK(u.begin() == LinkStatus::OK && u.commit() == LinkStatus::PENDING);
    u.svc.connectionClosed();
    CHECK(u.commit() == LinkStatus::PENDING);
}

static void commit_errors()
{
    {   // card removed, or another card inserted
        Rig t;
        CHECK(t.begin() == LinkStatus::OK);
        t.host.cardIn = false;
        CHECK(t.commit() == LinkStatus::CARD_CHANGED);
        t.host.cardIn = true; t.host.card = 8;
        CHECK(t.commit() == LinkStatus::CARD_CHANGED);
        t.host.card = 7;
        CHECK(t.commit() == LinkStatus::PENDING);                 // back in place: link still valid
        CHECK(t.host.children() == 0);
    }
    {   // unknown link, closed connection, expiry
        Rig t;
        t.link = "424242";
        CHECK(t.commit() == LinkStatus::LINK_EXPIRED);
        t.link = "not-a-number";
        CHECK(t.commit() == LinkStatus::LINK_EXPIRED);
        CHECK(t.begin() == LinkStatus::OK);
        t.svc.connectionClosed();
        CHECK(t.commit() == LinkStatus::LINK_EXPIRED);
        CHECK(t.begin() == LinkStatus::OK);
        t.host.now += ProfileLinkService::kLinkTtlMs - 1;
        t.host.now += 1;
        CHECK(t.commit() == LinkStatus::LINK_EXPIRED);
        CHECK(t.begin() == LinkStatus::OK);                       // a new link works
        CHECK(t.commit() == LinkStatus::PENDING);
    }
    {   // card allocated or capacity gone between begin and commit
        Rig t;
        CHECK(t.begin() == LinkStatus::OK);
        t.host.addChild(60, 7);
        CHECK(t.commit() == LinkStatus::CARD_IN_USE);
        Rig u;
        CHECK(u.begin() == LinkStatus::OK);
        u.host.addChild(60, 1); u.host.addChild(61, 2);
        CHECK(u.commit() == LinkStatus::PROFILE_LIMIT);
    }
    {   // profile id problems
        Rig t;
        CHECK(t.begin() == LinkStatus::OK);
        CHECK(t.commit("", "Mia") == LinkStatus::INVALID_PROFILE);
        CHECK(t.commit("abc", "Mia") == LinkStatus::INVALID_PROFILE);
        CHECK(t.commit("0", "Mia") == LinkStatus::INVALID_PROFILE);
        CHECK(t.commit("99999999999", "Mia") == LinkStatus::INVALID_PROFILE);
        t.host.addChild(91, 3);                                    // that profile is on another card
        CHECK(t.commit("91", "Mia") == LinkStatus::INVALID_PROFILE);
        CHECK(t.host.queued == 0);
    }
    {   // storage: not ready, busy, queue refused, save failures
        Rig t;
        CHECK(t.begin() == LinkStatus::OK);
        t.host.isReady = false;
        CHECK(t.commit() == LinkStatus::INVALID_STATE);
        t.host.isReady = true; t.host.storeBusy = true;
        CHECK(t.commit() == LinkStatus::BUSY);
        t.host.storeBusy = false; t.host.queueRefuses = true;
        CHECK(t.commit() == LinkStatus::BUSY);
        t.host.queueRefuses = false;
        CHECK(t.commit() == LinkStatus::PENDING);
        t.host.finish(LinkResult::StorageError);
        CHECK(t.commit() == LinkStatus::STORAGE_FAILURE && t.host.children() == 0);
        CHECK(t.commit() == LinkStatus::PENDING);                  // a retry tries the save again
        t.host.finish(LinkResult::RecoveryRequired);
        CHECK(t.commit() == LinkStatus::STORAGE_FAILURE && t.host.children() == 0);
        CHECK(t.commit() == LinkStatus::PENDING);
        t.host.finish(LinkResult::Conflict);
        CHECK(t.commit() == LinkStatus::INVALID_PROFILE && t.host.children() == 0);
    }
    {   // a second, different save while one runs
        Rig t;
        CHECK(t.begin() == LinkStatus::OK && t.commit() == LinkStatus::PENDING);
        CHECK(t.commit("92", "Leo") == LinkStatus::BUSY);
        CHECK(t.commit("91", "Leo") == LinkStatus::BUSY);
    }
}

static void second_child_links_after_first()
{
    Rig t;
    CHECK(t.linkOk("91", "Mia") == LinkStatus::OK);
    t.host.card = 8;
    CHECK(t.begin() == LinkStatus::OK && t.link == "1002");
    CHECK(t.commit("92", "Leo") == LinkStatus::PENDING);
    t.host.finish(LinkResult::Registered);
    CHECK(t.commit("92", "Leo") == LinkStatus::OK && t.pid == "92" && t.cid == "8");
    CHECK(t.host.children() == 2);
    t.host.card = 9;
    CHECK(t.begin() == LinkStatus::PROFILE_LIMIT);
}

static void dev_mock_card_flow()
{
    Rig t;
    t.host.cardIn = false;
    const uint32_t mockMask = kDevMockCardEnabled ? uint32_t{1} << kDevMockCard : 0u;
    CHECK(linkCardMask(0) == mockMask);
    CHECK(linkCardMask(uint32_t{1} << 15) == (mockMask | (uint32_t{1} << 15)));
    if (!kDevMockCardEnabled) {
        CHECK(t.begin() == LinkStatus::CARD_NOT_PRESENT);
        CHECK(t.host.queued == 0);
        return;
    }
    CHECK(t.begin() == LinkStatus::OK);
    CHECK(t.cardId == std::to_string(kDevMockCard) && !t.link.empty());
    const auto link = t.link;
    CHECK(t.begin() == LinkStatus::OK && t.link == link);
    CHECK(t.commit("bad") == LinkStatus::INVALID_PROFILE);
    CHECK(t.commit("91", "") == LinkStatus::INVALID_PROFILE);
    CHECK(t.commit() == LinkStatus::PENDING);
    CHECK(t.host.jobCard == kDevMockCard && t.host.children() == 0);
    CHECK(t.commit() == LinkStatus::PENDING && t.host.queued == 1);
    CHECK(t.begin() == LinkStatus::BUSY);
    CHECK(t.commit("92") == LinkStatus::BUSY);
    t.host.finish(LinkResult::Registered);
    CHECK(t.commit() == LinkStatus::OK && t.pid == "91" && t.cid == std::to_string(kDevMockCard));
    t.svc.connectionClosed();
    CHECK(t.commit() == LinkStatus::OK && t.host.queued == 1);
    CHECK(t.commit("92") == LinkStatus::INVALID_PROFILE);
    CHECK(t.commit("91", "Leo") == LinkStatus::INVALID_PROFILE);
    CHECK(t.begin() == LinkStatus::CARD_IN_USE);

    Rig limits;
    limits.host.cardIn = false;
    const uint8_t other = kDevMockCard == 31 ? 30 : 31;
    limits.host.addChild(1, other);
    limits.host.addChild(2, 29);
    CHECK(limits.begin() == LinkStatus::PROFILE_LIMIT);
    Rig fullAfterBegin;
    fullAfterBegin.host.cardIn = false;
    CHECK(fullAfterBegin.begin() == LinkStatus::OK);
    fullAfterBegin.host.addChild(1, other);
    fullAfterBegin.host.addChild(2, 29);
    CHECK(fullAfterBegin.commit() == LinkStatus::PROFILE_LIMIT);
    Rig usedAfterBegin;
    usedAfterBegin.host.cardIn = false;
    CHECK(usedAfterBegin.begin() == LinkStatus::OK);
    usedAfterBegin.host.addChild(1, kDevMockCard);
    CHECK(usedAfterBegin.commit() == LinkStatus::CARD_IN_USE);

    Rig errors;
    errors.host.cardIn = false;
    errors.host.storeBusy = true;
    CHECK(errors.begin() == LinkStatus::BUSY);
    errors.host.storeBusy = false;
    errors.host.occupiedUnreadable = true;
    CHECK(errors.begin() == LinkStatus::CARD_NOT_PRESENT); // no bypass for unreadable cards
    errors.host.occupiedUnreadable = false;
    CHECK(errors.begin() == LinkStatus::OK);
    errors.host.occupiedUnreadable = true;
    CHECK(errors.commit() == LinkStatus::CARD_CHANGED);
    errors.host.occupiedUnreadable = false;
    errors.host.now += ProfileLinkService::kLinkTtlMs;
    CHECK(errors.commit() == LinkStatus::LINK_EXPIRED);
    CHECK(errors.begin() == LinkStatus::OK);
    errors.svc.connectionClosed();
    CHECK(errors.commit() == LinkStatus::LINK_EXPIRED);
    CHECK(errors.begin() == LinkStatus::OK);
    errors.host.queueRefuses = true;
    CHECK(errors.commit() == LinkStatus::BUSY);
    errors.host.queueRefuses = false;
    CHECK(errors.commit() == LinkStatus::PENDING);
    errors.host.finish(LinkResult::StorageError);
    CHECK(errors.commit() == LinkStatus::STORAGE_FAILURE && errors.host.children() == 0);

    // A real card always wins. Matching numeric IDs cannot hide a source change.
    Rig physical;
    physical.host.card = kDevMockCard;
    CHECK(physical.begin() == LinkStatus::OK);
    physical.host.cardIn = false;
    CHECK(physical.commit() == LinkStatus::CARD_CHANGED);
    CHECK(physical.begin() == LinkStatus::BUSY);
    physical.svc.connectionClosed();
    CHECK(physical.begin() == LinkStatus::OK);
    physical.host.cardIn = true;
    CHECK(physical.commit() == LinkStatus::CARD_CHANGED);
    CHECK(physical.begin() == LinkStatus::BUSY);
    physical.svc.connectionClosed();
    CHECK(physical.begin() == LinkStatus::OK);
    CHECK(physical.cardId == std::to_string(kDevMockCard));
    CHECK(physical.commit() == LinkStatus::PENDING);
}

int main()
{
    begin_happy_and_retry(); begin_errors(); commit_happy_pending_then_committed();
    committed_retry_survives_reconnect_and_rejects_reuse(); save_finishing_after_disconnect_is_collected();
    commit_errors(); second_child_links_after_first(); dev_mock_card_flow();
    printf(failures ? "link service: %d FAILED\n" : "link service OK\n", failures);
    return failures ? 1 : 0;
}
