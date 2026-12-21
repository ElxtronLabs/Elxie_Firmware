// Host tests for the development touch card input together with the real link service.
// The adapter below mirrors main.cpp: an empty slot reports the virtual card, a begin without
// a card opens the touch window (or reports PROFILE_LIMIT), and a committed link clears it.
#include "profiles/ProfileLinkService.h"
#include "profiles/TouchCardInput.h"

#include <cstdio>
#include <cstring>

using namespace profiles;
using product::LinkStatus;
using profile_storage::LinkResult;
using Event = TouchCardInput::Event;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct Robot : LinkHost
{
    ProfileState st;
    TouchCardInput touch;
    int8_t physical = -1;  // valid physical profile card in the slot; -1 empty, -2 unreadable/uncalibrated
    uint32_t now = 1000;
    uint64_t nextRandom = 5001;
    bool jobQueued = false, failSave = false;
    profile_storage::LinkIdentity job{};
    char jobName[kNameBytes + 1]{};
    uint8_t jobCard = 0;
    bool resultReady = false;
    LinkResult result = LinkResult::Registered;
    ProfileLinkService service{*this};

    Robot() { st.robotId = 77; st.generation = 9; }
    bool ready() override { return true; }
    const ProfileState *state() override { return jobQueued ? nullptr : &st; }
    bool presentCard(uint8_t &card) override
    {
        if (physical < 0) return touch.presentCard(card, now);  // empty or unreadable: virtual card
        card = static_cast<uint8_t>(physical);
        return true;
    }
    bool slotEmpty() override { return physical == -1; }
    bool queueCommit(const profile_storage::LinkIdentity &l, const char *n, uint8_t c) override
    {
        if (jobQueued) return false;
        job = l; strcpy(jobName, n); jobCard = c; jobQueued = true; return true;
    }
    bool takeResult(LinkResult &r) override { if (!resultReady) return false; r = result; resultReady = false; return true; }
    uint64_t randomId() override { return nextRandom++; }
    uint32_t nowMs() override { return now; }

    // Storage worker: mirrors ProfileRegistration::finish (first link selects, later ones keep it).
    void worker()
    {
        if (!jobQueued) return;
        jobQueued = false;
        resultReady = true;
        if (failSave) { result = LinkResult::StorageError; return; }
        result = LinkResult::Registered;
        for (auto &c : st.children)
            if (!c.id)
            {
                c.id = job.profileId; c.card = jobCard; c.linkTransactionId = job.transactionId;
                strcpy(c.displayName, jobName);
                if (!st.activeId) st.activeId = c.id;
                ++st.syncRevision;
                return;
            }
    }

    // main.cpp LinkPortAdapter
    LinkStatus begin(std::string &linkId, std::string &cardId)
    {
        const auto s = service.begin(linkId, cardId);
        if (s != LinkStatus::CARD_NOT_PRESENT) return s;
        bool freeSlot = false;
        for (const auto &c : st.children) freeSlot = freeSlot || !c.id;
        if (!freeSlot) return LinkStatus::PROFILE_LIMIT;
        touch.arm(now);
        return s;
    }
    LinkStatus commit(const std::string &linkId, const char *profileId, const char *name, std::string &p, std::string &c)
    {
        for (int i = 0; i < 4; ++i)
        {
            const auto s = service.commit(linkId.c_str(), profileId, name, p, c);
            if (s != LinkStatus::PENDING)
            {
                if (s == LinkStatus::OK) touch.clear();
                return s;
            }
            worker();
        }
        return LinkStatus::PENDING;
    }
    void disconnect() { service.connectionClosed(); touch.clear(); }

    // Hold the sensor for ms, sampling every 10 ms. Returns the events seen.
    int press(uint32_t ms, bool idle, Event want, uint8_t *card = nullptr)
    {
        int seen = 0;
        uint8_t c = 0;
        for (uint32_t t = 0; t < ms; t += 10)
        {
            now += 10;
            if (touch.update(true, idle, state(), now, c) == want) { ++seen; if (card) *card = c; }
        }
        for (uint32_t t = 0; t < 100; t += 10)
        {
            now += 10;
            if (touch.update(false, idle, state(), now, c) == want) { ++seen; if (card) *card = c; }
        }
        return seen;
    }
};

static void enrollTwoAndSwitch()
{
    Robot r;
    uint8_t c = 0;
    r.touch.update(false, true, &r.st, r.now, c);  // first sample: released

    // Waiting for a tap: no card yet; the begin opens the window. A tap alone saves nothing.
    std::string link, card, outP, outC;
    CHECK(r.begin(link, card) == LinkStatus::CARD_NOT_PRESENT);
    CHECK(r.touch.enrolling(r.now));
    uint8_t presented = 0;
    CHECK(r.press(2000, true, Event::Presented, &presented) == 1);  // held: counted once
    CHECK(presented == kOwlCard);
    CHECK(!r.st.children[0].id && !r.st.children[1].id);

    CHECK(r.begin(link, card) == LinkStatus::OK);
    CHECK(card == "12");
    std::string again, againCard;
    CHECK(r.begin(again, againCard) == LinkStatus::OK && again == link);  // same pending link

    // Enrollment owns the sensor: no switch tap while the card is present.
    CHECK(r.press(100, true, Event::SwitchTap) == 0);

    // First save: selects the child, then the virtual card leaves the slot.
    CHECK(r.commit(link, "4001", "Maya", outP, outC) == LinkStatus::OK);
    CHECK(outP == "4001" && outC == "12");
    CHECK(r.st.activeId == 4001);
    CHECK(!r.touch.enrolling(r.now));
    uint8_t probe = 0;
    CHECK(!r.touch.presentCard(probe, r.now));

    // Lost reply: the same commit answers again with no card present.
    CHECK(r.commit(link, "4001", "Maya", outP, outC) == LinkStatus::OK && outC == "12");
    CHECK(r.commit(link, "4002", "Maya", outP, outC) == LinkStatus::INVALID_PROFILE);

    // One child: an idle tap has nothing to switch to.
    CHECK(r.press(100, true, Event::SwitchTap) == 0);

    // Return later: the remaining Turtle code, and the first child stays selected.
    CHECK(r.begin(link, card) == LinkStatus::CARD_NOT_PRESENT);
    CHECK(r.press(100, true, Event::Presented, &presented) == 1 && presented == kTurtleCard);
    CHECK(r.begin(link, card) == LinkStatus::OK && card == "13");
    CHECK(r.commit(link, "4002", "Arun", outP, outC) == LinkStatus::OK && outC == "13");
    CHECK(r.st.activeId == 4001);

    // Full roster: capacity is reported without a tap and nothing is overwritten.
    CHECK(r.begin(link, card) == LinkStatus::PROFILE_LIMIT);
    CHECK(!r.touch.enrolling(r.now));

    // Idle switching: a short tap asks for the other child; a hold (petting) never does.
    uint8_t target = 0;
    CHECK(r.press(100, true, Event::SwitchTap, &target) == 1 && target == 13);
    CHECK(r.press(1500, true, Event::SwitchTap) == 0);
    CHECK(r.press(100, false, Event::SwitchTap) == 0);  // not at idle home: gameplay keeps touch
    r.st.activeId = 4002;
    CHECK(r.press(100, true, Event::SwitchTap, &target) == 1 && target == 12);
    // Bounce shorter than the debounce is not a press.
    r.now += 10; r.touch.update(true, true, &r.st, r.now, c);
    r.now += 20; CHECK(r.touch.update(false, true, &r.st, r.now, c) == Event::None);
    r.now += 100; CHECK(r.touch.update(false, true, &r.st, r.now, c) == Event::None);
}

static void recoveryPaths()
{
    // Cancellation by timeout: the virtual card expires and the commit reports CARD_CHANGED.
    {
        Robot r;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card, p, cid;
        r.begin(link, card);
        CHECK(r.press(100, true, Event::Presented) == 1);
        CHECK(r.begin(link, card) == LinkStatus::OK);
        r.now += TouchCardInput::kPresenceMs;
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::CARD_CHANGED);
        CHECK(!r.st.children[0].id);
    }
    // An unanswered window expires: a later tap is not an enrollment tap.
    {
        Robot r;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card;
        r.begin(link, card);
        r.now += TouchCardInput::kWindowMs;
        CHECK(!r.touch.enrolling(r.now));
        CHECK(r.press(100, true, Event::Presented) == 0);
    }
    // Disconnect clears the window and the virtual card; a new connection gets a new link.
    {
        Robot r;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card, link2, p, cid;
        r.begin(link, card);
        CHECK(r.press(100, true, Event::Presented) == 1);
        CHECK(r.begin(link, card) == LinkStatus::OK);
        r.disconnect();
        CHECK(!r.touch.enrolling(r.now));
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::LINK_EXPIRED);
        CHECK(r.begin(link2, card) == LinkStatus::CARD_NOT_PRESENT);
        CHECK(r.press(100, true, Event::Presented) == 1);
        CHECK(r.begin(link2, card) == LinkStatus::OK && link2 != link);
    }
    // A physical card inserted after the tap changes the card at commit.
    {
        Robot r;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card, p, cid;
        r.begin(link, card);
        CHECK(r.press(100, true, Event::Presented) == 1);
        CHECK(r.begin(link, card) == LinkStatus::OK);
        r.physical = 20;
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::CARD_CHANGED);
        r.physical = -1;
        // Failed save: nothing is linked, the card stays present, and a retry succeeds.
        r.failSave = true;
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::STORAGE_FAILURE);
        CHECK(!r.st.children[0].id);
        CHECK(r.touch.presentCard(c, r.now) && c == kOwlCard);
        r.failSave = false;
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::OK);
    }
    // An uncalibrated reader that reads the empty slot as an invalid pattern does not block the tap.
    {
        Robot r;
        r.physical = -2;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card, p, cid;
        CHECK(r.begin(link, card) == LinkStatus::CARD_NOT_PRESENT);
        CHECK(r.press(100, true, Event::Presented) == 1);
        CHECK(r.begin(link, card) == LinkStatus::OK && card == "12");
        CHECK(r.commit(link, "4001", "Maya", p, cid) == LinkStatus::OK);
    }
    // A used card: a child already linked to 12 leaves 13 as the only virtual card.
    {
        Robot r;
        r.st.children[0].id = 9; r.st.children[0].card = kOwlCard; strcpy(r.st.children[0].displayName, "Old");
        r.st.activeId = 9;
        uint8_t c = 0;
        r.touch.update(false, true, &r.st, r.now, c);
        std::string link, card;
        r.begin(link, card);
        CHECK(r.press(100, true, Event::Presented, &c) == 1 && c == kTurtleCard);
    }
    // A touch held when input starts is not a press; storage busy ignores the tap.
    {
        TouchCardInput t;
        ProfileState st;
        st.robotId = 1; st.generation = 1;
        uint8_t c = 0;
        uint32_t now = 1;
        t.update(true, true, &st, now, c);
        t.arm(now);
        for (int i = 0; i < 50; ++i) CHECK(t.update(true, true, &st, now += 10, c) == Event::None);
        for (int i = 0; i < 10; ++i) t.update(false, true, &st, now += 10, c);
        Event e = Event::None;
        for (int i = 0; i < 10; ++i) { const auto ev = t.update(true, true, nullptr, now += 10, c); if (ev != Event::None) e = ev; }
        CHECK(e == Event::NoFreeCard);
        CHECK(!t.presentCard(c, now));
    }
}

int main()
{
    static_assert(kTouchCardMask == 0x3000u, "Owl 12 and Turtle 13");
    enrollTwoAndSwitch();
    recoveryPaths();
    if (failures)
    {
        printf("%d touch card check(s) failed\n", failures);
        return 1;
    }
    printf("Touch card enrollment tests passed\n");
    return 0;
}
