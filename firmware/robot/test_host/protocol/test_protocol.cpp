// Host tests for the product protocol engine, driven by the shared contract fixtures.
#include "ProductProtocol.h"
#include "../../src/profiles/CompanionSync.h"
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace product;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct FakePort : LinkPort
{
    bool isReady = true;
    LinkStatus beginStatus = LinkStatus::OK, commitStatus = LinkStatus::OK;
    int begins = 0, commits = 0, closed = 0;
    std::string lastLink, lastProfile, lastName;
    bool ready() override { return isReady; }
    LinkStatus begin(std::string &l, std::string &c) override { begins++; l = "777"; c = "5"; return beginStatus; }
    LinkStatus commit(const char *l, const char *p, const char *n, std::string &op, std::string &oc) override
    {
        commits++; lastLink = l; lastProfile = p; lastName = n; op = p; oc = "5"; return commitStatus;
    }
    void connectionClosed() override { closed++; }
};

struct FakeSync : SyncPort
{
    bool isReady = true;
    SyncStatus status = SyncStatus::OK;
    int begins = 0, pages = 0, finishes = 0, acks = 0, closed = 0;
    bool lastHasGen = false;
    uint64_t lastGen = 0, lastRev = 0;
    uint8_t lastCursors = 0;
    uint32_t lastProfile = 0, lastIndex = 0, lastSync = 0;
    bool ready() override { return isReady; }
    SyncStatus begin(bool hg, uint64_t g, const SyncCursorIn *c, uint8_t n, SyncManifest &m) override
    {
        begins++; lastHasGen = hg; lastGen = g; lastCursors = n;
        if (n) { lastProfile = c[0].profileId; lastRev = c[0].revision; }
        m.syncId = 3; m.generation = 5; m.throughRevision = 9007199254740994ULL; m.profileCount = 2;
        m.profiles[0] = {11, false, 1, {1}, 1};
        m.profiles[1] = {22, true, 0, {1, 2}, 2};
        return status;
    }
    SyncStatus page(uint32_t sid, uint32_t pid, uint32_t idx, SyncRecord &r) override
    {
        pages++; lastSync = sid; lastProfile = pid; lastIndex = idx;
        strcpy(r.missionId, "1.1"); r.revision = 9007199254740993ULL; r.bestStars = 2; r.completion = true; r.bonus = true;
        return status;
    }
    SyncStatus finish(uint32_t sid) override { finishes++; lastSync = sid; return status; }
    SyncStatus ackCloud(uint64_t g, uint32_t pid, uint64_t rev, uint64_t &out) override
    {
        acks++; lastGen = g; lastProfile = pid; lastRev = rev; out = rev; return status;
    }
    void connectionClosed() override { closed++; }
};

struct FakeApi : Api
{
    FakePort *port = nullptr;
    SyncPort *sync = nullptr;
    SyncPort *syncPort() override { return sync; }
    LinkPort *linkPort() override { return port; }
    State st;
    Err startErr = Err::OK, stopErr = Err::OK, acquireErr = Err::OK, honkErr = Err::OK, ledErr = Err::OK;
    uint16_t session = 17;
    SensorSample sample;
    int starts = 0, stopFreeRides = 0, acquires = 0, releases = 0, drives = 0, stops = 0, honks = 0, leds = 0, rules = 0;
    Err ruleErr = Err::OK;
    uint8_t lastRule = 0;
    uint16_t lastSession = 0, lastSeq = 0, lastDur = 0;
    int16_t lastX = 0, lastY = 0;
    uint8_t lastR = 0, lastG = 0, lastB = 0;

    const char *firmwareVersion() override { return "3.0.0"; }
    State state() override { return st; }
    Err startFreeRide(Activity &now) override { starts++; if (startErr == Err::OK) st.activity = Activity::FREE_RIDE; now = st.activity; return startErr; }
    Err stopFreeRide(Activity &now) override { stopFreeRides++; if (stopErr == Err::OK) st.activity = Activity::IDLE; now = st.activity; return stopErr; }
    Err acquireControl(AcquireResult &o) override
    {
        acquires++;
        if (acquireErr != Err::OK) return acquireErr;
        o.sessionId = session; o.leaseMs = 300; o.sessionIdleMs = 10000; o.previousOwner = st.owner; st.owner = Owner::APP;
        return Err::OK;
    }
    Err releaseControl(uint16_t sid, Owner &owner, Activity &act) override
    {
        releases++;
        if (st.owner != Owner::APP || sid != session) return Err::SESSION_EXPIRED;
        st.owner = st.remoteConnected ? Owner::REMOTE : Owner::NONE; st.activity = Activity::IDLE;
        owner = st.owner; act = st.activity;
        return Err::OK;
    }
    void drive(uint16_t sid, uint16_t seq, int16_t x, int16_t y) override { drives++; lastSession = sid; lastSeq = seq; lastX = x; lastY = y; }
    void stop() override { stops++; }
    Err honk(uint16_t d) override { honks++; lastDur = d; return honkErr; }
    Err setLedColor(uint8_t r, uint8_t g, uint8_t b) override { leds++; lastR = r; lastG = g; lastB = b; return ledErr; }
    int joins = 0, inputs = 0;
    uint32_t lastAttempt = 0;
    mission::RuleInput lastInput = mission::RuleInput::GO_ON;
    bool missionOpen = false;
    mission::RuleMissionView view;
    bool ruleMission(mission::RuleMissionView &out) override { out = view; return missionOpen; }
    Err joinMission(uint32_t attempt) override { joins++; lastAttempt = attempt; return ruleErr; }
    Err setMissionRule(uint32_t attempt, mission::RuleAction action) override { rules++; lastAttempt = attempt; lastRule = (uint8_t)action; return ruleErr; }
    Err missionInput(uint32_t attempt, mission::RuleInput input) override { inputs++; lastAttempt = attempt; lastInput = input; return ruleErr; }
    bool rulesOn = false;
    bool missionRules() override { return rulesOn; }
    SensorSample sensors() override { return sample; }
    Companion comp;
    Companion companion() override { return comp; }
};

struct Rec : Sink
{
    std::vector<std::string> control;
    std::vector<std::string> ordered;
    std::vector<std::pair<uint8_t, std::string>> stream;
    void sendControl(const std::string &f) override { control.push_back(f); ordered.push_back(f); }
    void sendStream(uint8_t k, const std::string &f) override { stream.push_back({k, f}); ordered.push_back(f); }
};

struct Rig
{
    FakeApi api;
    Rec rec;
    Protocol p;
    uint32_t now = 1000;
    JsonDocument emitted; // for the contract checker
    Rig(bool hello = true)
    {
        p.begin(&api, &rec);
        api.st.robotBatteryPct = 80;
        if (hello) sendHello();
    }
    static JsonDocument parse(const std::string &s) { JsonDocument d; deserializeJson(d, s); return d; }
    void record(const char *to, const std::string &frame)
    {
        JsonObject o = emitted.add<JsonObject>();
        if (to) o["to"] = to;
        o["frame"] = parse(frame);
    }
    // send one frame; returns the first control reply (null doc if none)
    JsonDocument send(const std::string &frame)
    {
        std::string reqName = parse(frame)["name"] | "";
        const size_t before = rec.control.size();
        p.onFrame(frame.c_str(), now);
        JsonDocument first;
        for (size_t i = before; i < rec.control.size(); i++)
        {
            JsonDocument d = parse(rec.control[i]);
            const bool isRes = strcmp(d["type"] | "", "res") == 0;
            record(isRes ? reqName.c_str() : nullptr, rec.control[i]);
            if (i == before) first = d;
        }
        return first;
    }
    void sendHello() { send(R"({"v":1,"type":"cmd","id":"h","name":"device.hello","data":{"client":{"name":"t","version":"1"},"protocol":{"major":1,"minor":0}}})"); rec.control.clear(); }
    void tick(uint32_t dt)
    {
        now += dt;
        const size_t before = rec.stream.size();
        p.tick(now);
        for (size_t i = before; i < rec.stream.size(); i++) record(nullptr, rec.stream[i].second);
    }
    void event(std::function<void()> f)
    {
        const size_t before = rec.control.size();
        f();
        for (size_t i = before; i < rec.control.size(); i++) record(nullptr, rec.control[i]);
    }
};

static std::string cmd(const char *name, const char *data = "{}", const char *id = "c1", const char *type = "cmd")
{
    return std::string(R"({"v":1,"type":")") + type + R"(","id":")" + id + R"(","name":")" + name + R"(","data":)" + data + "}";
}
static const char *err(JsonDocument &d) { return d["error"]["code"] | ""; }

// ------------------------------------------------------------------ scenarios

static bool advertises(JsonDocument &r, const char *cap)
{
    for (JsonVariant c : r["data"]["capabilities"].as<JsonArray>())
        if (!strcmp(c | "", cap)) return true;
    return false;
}
static const char *kHello = R"({"v":1,"type":"cmd","id":"h","name":"device.hello","data":{"client":{"name":"t","version":"1"},"protocol":{"major":1,"minor":0}}})";
static std::string linkCmd(const char *id, const char *name = "Mia", const char *link = "777", const char *profile = "91")
{
    return std::string(R"({"v":1,"type":"cmd","id":")") + id + R"(","name":"profile.link","data":{"linkId":")" + link +
           R"(","profileId":")" + profile + R"(","name":")" + name + R"("}})";
}

static void link_capability_only_when_ready()
{
    Rig none(false);
    CHECK(!advertises(*std::make_unique<JsonDocument>(none.send(kHello)), "profile.link"));
    FakePort port;
    port.isReady = false;
    Rig a(false);
    a.api.port = &port;
    JsonDocument r = a.send(kHello);
    CHECK(!advertises(r, "profile.link"));
    port.isReady = true;
    a.p.onDisconnect();
    r = a.send(kHello);
    CHECK(advertises(r, "profile.link"));
    // Not ready later: both operations are refused with INVALID_STATE.
    port.isReady = false;
    r = a.send(cmd("profile.beginLink", "{}", "b1"));
    CHECK(!strcmp(err(r), "INVALID_STATE") && port.begins == 0);
    r = a.send(linkCmd("l1"));
    CHECK(!strcmp(err(r), "INVALID_STATE") && port.commits == 0);
}

static void begin_link_replies_and_maps_errors()
{
    FakePort port;
    Rig t;
    t.api.port = &port;
    JsonDocument r = t.send(cmd("profile.beginLink", "{}", "b1"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["linkId"] | "", "777") && !strcmp(r["data"]["cardId"] | "", "5"));
    struct { LinkStatus s; const char *code; } rows[] = {
        {LinkStatus::INVALID_STATE, "INVALID_STATE"}, {LinkStatus::BUSY, "BUSY"},
        {LinkStatus::CARD_NOT_PRESENT, "CARD_NOT_PRESENT"}, {LinkStatus::CARD_IN_USE, "CARD_IN_USE"},
        {LinkStatus::PROFILE_LIMIT, "PROFILE_LIMIT"}};
    for (auto &row : rows)
    {
        port.beginStatus = row.s;
        r = t.send(cmd("profile.beginLink", "{}", "b2"));
        CHECK(r["ok"] == false && !strcmp(err(r), row.code));
    }
    // beginLink is a command: sending it as a query is malformed.
    r = t.send(cmd("profile.beginLink", "{}", "b3", "query"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
}

static void link_replies_validates_and_maps_errors()
{
    FakePort port;
    Rig t;
    t.api.port = &port;
    JsonDocument r = t.send(linkCmd("l1"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["profileId"] | "", "91") && !strcmp(r["data"]["cardId"] | "", "5"));
    CHECK(port.lastLink == "777" && port.lastName == "Mia");
    // 14 characters pass even when multi-byte; 15 or none are malformed and never reach the port.
    int before = port.commits;
    r = t.send(linkCmd("l2", "\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9"));
    CHECK(r["ok"] == true && port.commits == before + 1);
    before = port.commits;
    r = t.send(linkCmd("l3", "123456789012345"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    r = t.send(linkCmd("l4", ""));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    r = t.send(R"({"v":1,"type":"cmd","id":"l5","name":"profile.link","data":{"linkId":"777","name":"Mia"}})");
    CHECK(!strcmp(err(r), "INVALID_MESSAGE") && port.commits == before);
    struct { LinkStatus s; const char *code; } rows[] = {
        {LinkStatus::INVALID_STATE, "INVALID_STATE"}, {LinkStatus::BUSY, "BUSY"},
        {LinkStatus::CARD_CHANGED, "CARD_CHANGED"}, {LinkStatus::CARD_IN_USE, "CARD_IN_USE"},
        {LinkStatus::LINK_EXPIRED, "LINK_EXPIRED"}, {LinkStatus::PROFILE_LIMIT, "PROFILE_LIMIT"},
        {LinkStatus::INVALID_PROFILE, "INVALID_PROFILE"}, {LinkStatus::STORAGE_FAILURE, "STORAGE_FAILURE"}};
    for (auto &row : rows)
    {
        port.commitStatus = row.s;
        r = t.send(linkCmd("l6"));
        CHECK(r["ok"] == false && !strcmp(err(r), row.code));
    }
}

static void link_waits_for_the_save_and_announces_a_new_selection()
{
    FakePort port;
    Rig t;
    t.api.port = &port;
    t.api.comp = Companion{true, 4242, 3, 7, 0};
    port.commitStatus = LinkStatus::PENDING;
    JsonDocument r = t.send(linkCmd("l1"));
    CHECK(r.isNull() && t.rec.control.empty());               // no reply while the save runs
    r = t.send(linkCmd("l2"));
    CHECK(!strcmp(err(r), "BUSY") && port.commits == 1);       // one save at a time
    t.rec.control.clear();
    t.tick(10);
    CHECK(t.rec.control.empty() && port.commits == 2);        // polled again, still saving
    port.commitStatus = LinkStatus::OK;
    t.api.comp = Companion{true, 4242, 3, 8, 91};              // the first child became active
    t.rec.control.clear();
    t.event([&] { t.p.tick(t.now + 10); });
    CHECK(t.rec.control.size() == 2);
    JsonDocument reply = Rig::parse(t.rec.control[0]), ev = Rig::parse(t.rec.control[1]);
    CHECK(!strcmp(reply["id"] | "", "l1") && reply["ok"] == true && !strcmp(reply["data"]["profileId"] | "", "91"));
    CHECK(!strcmp(ev["name"] | "", "profile.changed") && !strcmp(ev["data"]["activeProfileId"] | "", "91"));
    t.rec.control.clear();
    t.tick(10);
    CHECK(t.rec.control.empty());                              // answered once

    // A save that fails answers the failure; no event.
    port.commitStatus = LinkStatus::PENDING;
    t.send(linkCmd("l3"));
    port.commitStatus = LinkStatus::STORAGE_FAILURE;
    t.rec.control.clear();
    t.tick(10);
    CHECK(t.rec.control.size() == 1 && !strcmp(err(*std::make_unique<JsonDocument>(Rig::parse(t.rec.control[0]))), "STORAGE_FAILURE"));

    // Disconnect drops the waiting reply and tells the port; nothing is sent after reconnect.
    port.commitStatus = LinkStatus::PENDING;
    t.send(linkCmd("l4"));
    const int closedBefore = port.closed;
    t.p.onDisconnect();
    CHECK(port.closed == closedBefore + 1);
    t.rec.control.clear();
    port.commitStatus = LinkStatus::OK;
    t.p.tick(t.now + 50);
    CHECK(t.rec.control.empty());
}

static std::string q(const char *name, const char *data, const char *id) { return cmd(name, data, id, "query"); }

// Exercise the protocol gate against the actual full-roster completion checks.
struct VitalSource : profiles::SyncSource
{
    profiles::SyncSnapshot snap;
    bool unavailable = false;
    VitalSource()
    {
        snap.cursor = {77, 5, 10};
        snap.childCount = 2;
        snap.children[0].profileId = 11;
        snap.children[1].profileId = 22;
        for (auto &child : snap.children)
        {
            child.progress.bestStars[0] = 1;
            child.evidence[0] = 1;
        }
    }
    bool robotId(uint32_t &out) override { out = 77; return true; }
    profiles::SyncRead head(uint32_t, profiles::SyncCursor &out) override
    {
        out = snap.cursor;
        return unavailable ? profiles::SyncRead::Unavailable : profiles::SyncRead::Ok;
    }
    profiles::SyncRead changes(profiles::SyncCursor, profiles::MissionChanges &out) override
    {
        out = {}; out.through = snap.cursor; // the no-change delta case
        return profiles::SyncRead::Ok;
    }
    profiles::SyncRead snapshot(uint32_t, uint32_t, profiles::SyncSnapshot &out) override
    { out = snap; return profiles::SyncRead::Ok; }
    profiles::CloudResult confirmCloud(profiles::SyncCursor) override { return profiles::CloudResult::Failed; }
    profiles::SyncRead cloudHead(uint32_t, profiles::SyncCursor &out) override
    { out = {77, 5, 0}; return profiles::SyncRead::Ok; }
};

static JsonDocument vitalFrames;
static void saveVitalFrames(Rig &t)
{
    for (JsonVariant frame : t.emitted.as<JsonArray>()) vitalFrames.add(frame);
}
static std::string beginVital(Rig &t, bool unchanged = false)
{
    JsonDocument r = t.send(q("sync.begin", unchanged ?
        R"({"generation":"5","cursors":[{"profileId":"11","revision":"10"},{"profileId":"22","revision":"10"}]})" :
        R"({"generation":null,"cursors":[]})", "begin"));
    CHECK(r["ok"] == true);
    return r["data"]["syncId"] | "";
}
static JsonDocument finishVital(Rig &t, const std::string &sid)
{
    return t.send(cmd("sync.finish", ("{\"syncId\":\"" + sid + "\"}").c_str(), "finish"));
}
static void pageVital(Rig &t, const std::string &sid, const char *pid)
{
    const std::string data = "{\"syncId\":\"" + sid + "\",\"profileId\":\"" + pid + "\",\"index\":0}";
    JsonDocument r = t.send(q("sync.page", data.c_str(), "page"));
    CHECK(r["ok"] == true);
}

static void vital_empty_and_unchanged_sync()
{
    for (bool unchanged : {false, true})
    {
        VitalSource source;
        if (!unchanged) source.snap.childCount = 0;
        profiles::CompanionSync sync(source);
        Rig t(false); t.api.sync = &sync;
        JsonDocument r = t.send(kHello);
        CHECK(advertises(r, "sync.progress") && advertises(r, "telemetry.status"));
        t.tick(2000); CHECK(t.rec.stream.empty());
        const std::string sid = beginVital(t, unchanged);
        r = Rig::parse(t.rec.control.back());
        CHECK(r["data"]["profiles"].size() == (unchanged ? 2 : 0));
        JsonArray children = r["data"]["profiles"].as<JsonArray>();
        for (JsonObject child : children)
            CHECK(child["recordCount"] == 0 && !strcmp(child["mode"] | "", "delta"));
        t.tick(2000); CHECK(t.rec.stream.empty());
        r = finishVital(t, sid);
        CHECK(r["ok"] == true && r["data"]["statusStreaming"] == true);
        CHECK(t.rec.stream.empty()); // finish only queues its response
        t.tick(0);
        CHECK(t.rec.stream.size() == 1 && t.rec.stream.back().first == 0);
        CHECK(Rig::parse(t.rec.ordered[t.rec.ordered.size() - 2])["id"] == "finish");
        CHECK(Rig::parse(t.rec.ordered.back())["name"] == "telemetry.status");
        r = finishVital(t, sid); CHECK(r["ok"] == true);
        t.tick(999); CHECK(t.rec.stream.size() == 1);
        t.tick(1); CHECK(t.rec.stream.size() == 2);
        CHECK(Rig::parse(t.rec.stream.back().second)["data"]["seq"] == 1);
        // Cloud is unavailable and no cloud ack is required to start status.
        CHECK(source.snap.cursor.revision == 10);
        saveVitalFrames(t);
    }
}

static void vital_incomplete_reconnect_and_later_sync()
{
    VitalSource source;
    profiles::CompanionSync sync(source);
    Rig t(false); t.api.sync = &sync; t.sendHello();
    source.unavailable = true;
    JsonDocument r = t.send(q("sync.begin", R"({"generation":null,"cursors":[]})", "busy"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));
    t.tick(2000); CHECK(t.rec.stream.empty());
    source.unavailable = false;
    std::string sid = beginVital(t);
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "INVALID_STATE"));
    pageVital(t, sid, "11");
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "INVALID_STATE"));
    t.tick(2000); CHECK(t.rec.stream.empty()); // B has not been served
    t.p.onDisconnect(); t.tick(2000); t.sendHello();
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "TRANSFER_EXPIRED"));
    t.tick(2000); CHECK(t.rec.stream.empty()); // abandoned transfer cannot open gate
    sid = beginVital(t);
    pageVital(t, sid, "11"); pageVital(t, sid, "22");
    ++source.snap.cursor.generation;
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "TRANSFER_EXPIRED"));
    t.tick(2000); CHECK(t.rec.stream.empty()); // changed generation invalidated served pages
    sid = beginVital(t);
    pageVital(t, sid, "11"); pageVital(t, sid, "22");
    r = finishVital(t, sid); CHECK(r["ok"] == true);
    t.tick(0); CHECK(t.rec.stream.size() == 1);
    // A later incomplete/failed/manual sync leaves cadence and sequence intact.
    t.tick(500);
    sid = beginVital(t);
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "INVALID_STATE"));
    t.tick(499); CHECK(t.rec.stream.size() == 1);
    t.tick(1); CHECK(t.rec.stream.size() == 2);
    CHECK(Rig::parse(t.rec.stream.back().second)["data"]["seq"] == 1);
    pageVital(t, sid, "11"); pageVital(t, sid, "22");
    r = finishVital(t, sid); CHECK(r["ok"] == true);
    t.tick(0); CHECK(t.rec.stream.size() == 2);
    t.tick(1000); CHECK(t.rec.stream.size() == 3);
    CHECK(Rig::parse(t.rec.stream.back().second)["data"]["seq"] == 2);
    t.p.onDisconnect(); t.sendHello();
    const size_t n = t.rec.stream.size();
    t.tick(2000); CHECK(t.rec.stream.size() == n);
    r = finishVital(t, sid); CHECK(!strcmp(err(r), "TRANSFER_EXPIRED"));
    sid = beginVital(t);
    pageVital(t, sid, "11"); pageVital(t, sid, "22");
    r = finishVital(t, sid); CHECK(r["ok"] == true);
    t.tick(0); CHECK(t.rec.stream.size() == n + 1);
    CHECK(t.api.acquires == 0 && t.api.starts == 0 && t.api.drives == 0);
    saveVitalFrames(t);
}

static void vital_explicit_status_is_atomic_and_capability_scoped()
{
    FakeSync sync;
    Rig t(false); t.api.sync = &sync; t.sendHello();
    t.api.st.owner = Owner::APP;
    // Temporary storage unavailability must not turn this connection back into P2.
    sync.isReady = false;
    t.sendHello();
    for (const char *op : {"telemetry.subscribe", "telemetry.unsubscribe"})
    {
        for (const char *groups : {R"({"groups":["status"]})", R"({"groups":["sensors","status"]})"})
        {
            JsonDocument r = t.send(cmd(op, groups));
            CHECK(r["ok"] == false && !strcmp(err(r), "INVALID_STATE"));
        }
    }
    t.tick(2000); CHECK(t.rec.stream.empty()); // rejected mixed subscribe did not add sensors
    JsonDocument r = t.send(cmd("telemetry.subscribe", R"({"groups":["sensors"]})"));
    CHECK(r["ok"] == true); t.tick(0);
    CHECK(t.rec.stream.size() == 1 && t.rec.stream.back().first == 1);
    sync.isReady = true;
    r = t.send(cmd("sync.finish", R"({"syncId":"3"})")); CHECK(r["ok"] == true);
    for (const char *op : {"telemetry.subscribe", "telemetry.unsubscribe"})
    {
        for (const char *groups : {R"({"groups":["status"]})", R"({"groups":["status","sensors"]})"})
        {
            r = t.send(cmd(op, groups));
            CHECK(!strcmp(err(r), "INVALID_STATE"));
        }
    }
    t.tick(1000);
    CHECK(t.rec.stream.size() == 3 && t.rec.stream[1].first == 0 && t.rec.stream[2].first == 1);
    r = t.send(cmd("telemetry.unsubscribe", R"({"groups":["sensors"]})")); CHECK(r["ok"] == true);
    t.tick(1000); CHECK(t.rec.stream.size() == 4 && t.rec.stream.back().first == 0);
    saveVitalFrames(t);

    t.p.onDisconnect(); sync.isReady = false; t.sendHello();
    r = t.send(cmd("telemetry.subscribe", R"({"groups":["status"]})")); CHECK(r["ok"] == true);
    t.rec.stream.clear(); t.tick(0); CHECK(t.rec.stream.size() == 1);
    r = t.send(cmd("telemetry.unsubscribe", R"({"groups":["status"]})")); CHECK(r["ok"] == true);
    t.tick(1000); CHECK(t.rec.stream.size() == 1); // P2 explicit unsubscribe still stops status
}

static void vital_status_fields_and_freshness()
{
    FakeSync sync;
    Rig t(false); t.api.sync = &sync; t.sendHello();
    t.send(cmd("sync.finish", R"({"syncId":"3"})"));
    struct { int16_t pct; int32_t age; bool fresh; } cases[] = {
        {-1, -1, false}, {0, 0, true}, {100, 10000, true}, {55, 10001, false},
        {-1, 123, false}, {55, -1, false}, {101, 1, false}};
    for (auto c : cases)
    {
        t.api.st.remoteConnected = true;
        t.api.st.remoteBatteryPct = c.pct; t.api.st.remoteBatteryAgeMs = c.age;
        t.tick(1000);
        JsonDocument r = Rig::parse(t.rec.stream.back().second);
        JsonObject d = r["data"].as<JsonObject>();
        CHECK(d.size() == 6 && d["seq"].is<uint16_t>() && d["uptimeMs"] == t.now);
        CHECK(d["robotBatteryPct"] == 80 && d["remoteConnected"] == true);
        CHECK(d["remoteBatteryPct"].isNull() == !c.fresh && d["remoteBatteryAgeMs"].isNull() == !c.fresh);
        if (c.fresh) CHECK(d["remoteBatteryPct"] == c.pct && d["remoteBatteryAgeMs"] == c.age);
    }
    // Unsigned uptime arithmetic preserves cadence across millis() rollover.
    t.now = UINT32_MAX - 500; t.tick(0);
    size_t n = t.rec.stream.size();
    t.tick(999); CHECK(t.rec.stream.size() == n);
    t.tick(1); CHECK(t.rec.stream.size() == n + 1);
    saveVitalFrames(t);
}

static void sync_capability_only_when_ready()
{
    FakeSync sp;
    sp.isReady = false;
    Rig a(false);
    a.api.sync = &sp;
    CHECK(!advertises(*std::make_unique<JsonDocument>(a.send(kHello)), "sync.progress"));
    sp.isReady = true;
    a.p.onDisconnect();
    CHECK(sp.closed >= 1);
    JsonDocument r = a.send(kHello);
    CHECK(advertises(r, "sync.progress"));
    sp.isReady = false;
    r = a.send(q("sync.begin", R"({"generation":null,"cursors":[]})", "b1"));
    CHECK(!strcmp(err(r), "INVALID_STATE") && sp.begins == 0);
    Rig none;
    r = none.send(q("sync.begin", R"({"generation":null,"cursors":[]})", "b1"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));
}

static void sync_begin_replies_and_validates()
{
    FakeSync sp;
    Rig t;
    t.api.sync = &sp;
    JsonDocument r = t.send(q("sync.begin", R"({"generation":"5","cursors":[{"profileId":"11","revision":"9007199254740992"}]})", "b1"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["syncId"] | "", "3") && !strcmp(r["data"]["throughRevision"] | "", "9007199254740994"));
    CHECK(sp.lastHasGen && sp.lastGen == 5 && sp.lastCursors == 1 && sp.lastProfile == 11 && sp.lastRev == 9007199254740992ULL);
    CHECK(!strcmp(r["data"]["profiles"][0]["mode"] | "", "delta") && !strcmp(r["data"]["profiles"][1]["mode"] | "", "snapshot"));
    CHECK(r["data"]["profiles"][1]["unlockedAdventures"].size() == 2 && r["data"]["profiles"][0]["recordCount"] == 1);
    r = t.send(q("sync.begin", R"({"generation":null,"cursors":[]})", "b2"));
    CHECK(r["ok"] == true && !sp.lastHasGen && sp.lastCursors == 0);
    const char *bad[] = {
        R"({"generation":"05","cursors":[]})", R"({"generation":"18446744073709551616","cursors":[]})",
        R"({"generation":5,"cursors":[]})", R"({"cursors":[]})", R"({"generation":"5"})",
        R"({"generation":null,"cursors":[{"profileId":"11","revision":"1"}]})",
        R"({"generation":"5","cursors":[{"profileId":"1","revision":"1"},{"profileId":"2","revision":"1"},{"profileId":"3","revision":"1"}]})",
        R"({"generation":"5","cursors":[{"profileId":"11","revision":1}]})"};
    const int before = sp.begins;
    for (const char *b : bad)
    {
        r = t.send(q("sync.begin", b, "bx"));
        CHECK(r["ok"] == false && !strcmp(err(r), "INVALID_MESSAGE"));
    }
    r = t.send(q("sync.begin", R"({"generation":"5","cursors":[{"profileId":"child-a","revision":"1"}]})", "bp"));
    CHECK(!strcmp(err(r), "INVALID_PROFILE") && sp.begins == before);
    r = t.send(cmd("sync.begin", R"({"generation":null,"cursors":[]})", "bc"));  // wrong frame type
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    struct { SyncStatus s; const char *code; } rows[] = {
        {SyncStatus::INVALID_STATE, "INVALID_STATE"}, {SyncStatus::INVALID_PROFILE, "INVALID_PROFILE"},
        {SyncStatus::BUSY, "BUSY"}, {SyncStatus::STORAGE_FAILURE, "STORAGE_FAILURE"}};
    for (auto &row : rows)
    {
        sp.status = row.s;
        r = t.send(q("sync.begin", R"({"generation":null,"cursors":[]})", "be"));
        CHECK(r["ok"] == false && !strcmp(err(r), row.code));
    }
}

static void sync_page_finish_and_ack()
{
    FakeSync sp;
    Rig t;
    t.api.sync = &sp;
    JsonDocument r = t.send(q("sync.page", R"({"syncId":"3","profileId":"11","index":0})", "p1"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["syncId"] | "", "3") && !strcmp(r["data"]["profileId"] | "", "11") && r["data"]["index"] == 0);
    CHECK(!strcmp(r["data"]["record"]["missionId"] | "", "1.1") && !strcmp(r["data"]["record"]["revision"] | "", "9007199254740993"));
    CHECK(r["data"]["record"]["objectives"]["bonus"] == true && r["data"]["record"]["objectives"]["anotherApproach"] == false);
    CHECK(sp.lastSync == 3 && sp.lastProfile == 11 && sp.lastIndex == 0);
    const char *bad[] = {R"({"syncId":"3","profileId":"11","index":-1})", R"({"syncId":"3","profileId":"11","index":65535})",
                         R"({"syncId":"3","profileId":"11"})", R"({"syncId":"","profileId":"11","index":0})"};
    for (const char *b : bad)
    {
        r = t.send(q("sync.page", b, "px"));
        CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    }
    const int pages = sp.pages;
    r = t.send(q("sync.page", R"({"syncId":"transfer-1","profileId":"11","index":0})", "pe"));
    CHECK(!strcmp(err(r), "TRANSFER_EXPIRED") && sp.pages == pages);
    r = t.send(q("sync.page", R"({"syncId":"3","profileId":"child-a","index":0})", "pq"));
    CHECK(!strcmp(err(r), "INVALID_PROFILE") && sp.pages == pages);
    struct { SyncStatus s; const char *code; } rows[] = {
        {SyncStatus::INVALID_MESSAGE, "INVALID_MESSAGE"}, {SyncStatus::INVALID_STATE, "INVALID_STATE"},
        {SyncStatus::TRANSFER_EXPIRED, "TRANSFER_EXPIRED"}};
    for (auto &row : rows)
    {
        sp.status = row.s;
        r = t.send(q("sync.page", R"({"syncId":"3","profileId":"11","index":1})", "pr"));
        CHECK(!strcmp(err(r), row.code));
        r = t.send(cmd("sync.finish", R"({"syncId":"3"})", "fr"));
        CHECK(!strcmp(err(r), row.code == std::string("INVALID_MESSAGE") ? "INVALID_STATE" : row.code) || row.s == SyncStatus::INVALID_MESSAGE);
    }
    sp.status = SyncStatus::OK;

    // The status stream is off until the first successful finish; a failed one leaves it off.
    t.api.st.robotBatteryPct = 70;
    t.tick(1000); t.tick(1000);
    CHECK(t.rec.stream.empty());
    sp.status = SyncStatus::INVALID_STATE;
    t.send(cmd("sync.finish", R"({"syncId":"3"})", "f0"));
    t.tick(1000);
    CHECK(t.rec.stream.empty());
    sp.status = SyncStatus::OK;
    r = t.send(cmd("sync.finish", R"({"syncId":"3"})", "f1"));
    CHECK(r["ok"] == true && r["data"]["statusStreaming"] == true);
    t.tick(0); t.tick(1000);
    CHECK(!t.rec.stream.empty() && t.rec.stream[0].first == 0);
    r = t.send(cmd("sync.finish", R"({"syncId":"3"})", "f2"));  // idempotent repeat
    CHECK(r["ok"] == true);
    r = t.send(cmd("sync.finish", "{}", "f3"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    r = t.send(cmd("sync.finish", R"({"syncId":"transfer-1"})", "f4"));
    CHECK(!strcmp(err(r), "TRANSFER_EXPIRED"));
    // Disconnect clears the gate.
    t.p.onDisconnect();
    t.sendHello();
    t.rec.stream.clear();
    t.tick(1000); t.tick(1000);
    CHECK(t.rec.stream.empty());

    r = t.send(cmd("sync.ackCloud", R"({"generation":"5","profileId":"11","throughRevision":"9007199254740994"})", "a1"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["throughRevision"] | "", "9007199254740994") && !strcmp(r["data"]["generation"] | "", "5") &&
          !strcmp(r["data"]["profileId"] | "", "11") && sp.lastRev == 9007199254740994ULL && sp.lastGen == 5);
    const char *badAck[] = {R"({"generation":"5","profileId":"11","throughRevision":"18446744073709551616"})",
                            R"({"generation":"5","profileId":"11"})", R"({"generation":"5","profileId":"11","throughRevision":4})"};
    for (const char *b : badAck)
    {
        r = t.send(cmd("sync.ackCloud", b, "ax"));
        CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    }
    sp.status = SyncStatus::STORAGE_FAILURE;
    r = t.send(cmd("sync.ackCloud", R"({"generation":"5","profileId":"11","throughRevision":"1"})", "a2"));
    CHECK(!strcmp(err(r), "STORAGE_FAILURE"));
    // Before the handshake nothing reaches the port.
    Rig cold(false);
    cold.api.sync = &sp;
    const int finishes = sp.finishes;
    r = cold.send(cmd("sync.finish", R"({"syncId":"3"})", "c1"));
    CHECK(!strcmp(err(r), "INVALID_STATE") && sp.finishes == finishes);
}

static void before_hello_only_stop_works()
{
    Rig t(false);
    JsonDocument r = t.send(cmd("device.getState", "{}", "q1", "query"));
    CHECK(r["ok"] == false && !strcmp(err(r), "INVALID_STATE"));
    r = t.send(cmd("control.acquire"));
    CHECK(!strcmp(err(r), "INVALID_STATE") && t.api.acquires == 0);
    t.p.onFrame(R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":0,"y":500}})", t.now);
    CHECK(t.api.drives == 0);
    r = t.send(cmd("control.stop"));
    CHECK(r["ok"] == true && t.api.stops == 1);
}

static void hello_negotiates_version()
{
    Rig t(false);
    JsonDocument r = t.send(R"({"v":1,"type":"cmd","id":"h1","name":"device.hello","data":{"client":{"name":"app","version":"1.2"},"protocol":{"major":2,"minor":0}}})");
    CHECK(r["ok"] == false && !strcmp(err(r), "VERSION_MISMATCH") && !t.p.handshakeDone());
    r = t.send(cmd("device.getState", "{}", "q1", "query"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));                 // still locked after a failed hello
    r = t.send(R"({"v":1,"type":"cmd","id":"h2","name":"device.hello","data":{"client":{"name":"app","version":"1.2"},"protocol":{"major":1,"minor":7}}})");
    CHECK(r["ok"] == true && t.p.handshakeDone());           // a newer minor is fine
    CHECK(r["data"]["protocol"]["major"] == 1);
    CHECK(!strcmp(r["data"]["firmware"] | "", "3.0.0"));
    CHECK(r["data"]["capabilities"].size() == 6);
    CHECK(!strcmp(r["id"] | "", "h2"));
}

static void get_state_reports_the_robot()
{
    Rig t;
    t.api.st = State{Activity::FREE_RIDE, Owner::REMOTE, true, 76, 55};
    JsonDocument r = t.send(cmd("device.getState", "{}", "q1", "query"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["activity"] | "", "freeRide") && !strcmp(r["data"]["owner"] | "", "remote"));
    CHECK(r["data"]["remoteConnected"] == true && r["data"]["robotBatteryPct"] == 76 && r["data"]["remoteBatteryPct"] == 55);
    t.api.st.remoteBatteryPct = -1;
    r = t.send(cmd("device.getState", "{}", "q2", "query"));
    CHECK(r["data"]["remoteBatteryPct"].isNull());
}

static void companion_capability_state_and_change_event()
{
    // No companion state: no capability and no companion object.
    Rig none;
    JsonDocument r = none.send(cmd("device.getState", "{}", "q0", "query"));
    CHECK(r["data"]["companion"].isNull());
    none.rec.control.clear();
    none.event([&] { none.p.notifyProfileChanged(Companion{}); });
    CHECK(none.rec.control.empty());

    Rig t(false);
    t.api.comp = Companion{true, 4242, 3, 7, 0};
    t.p.notifyProfileChanged(t.api.comp);
    CHECK(t.rec.control.empty());                            // nothing before hello
    r = t.send(R"({"v":1,"type":"cmd","id":"h","name":"device.hello","data":{"client":{"name":"t","version":"1"},"protocol":{"major":1,"minor":0}}})");
    bool adv = false;
    for (JsonVariant c : r["data"]["capabilities"].as<JsonArray>()) adv |= !strcmp(c | "", "profile.active");
    CHECK(adv && r["data"]["capabilities"].size() == 7 && !strcmp(r["data"]["firmware"] | "", "3.0.0"));
    t.rec.control.clear();

    r = t.send(cmd("device.getState", "{}", "q1", "query"));
    JsonObject c = r["data"]["companion"];
    CHECK(!strcmp(c["robotId"] | "", "4242") && !strcmp(c["name"] | "", "ELXIE") && !strcmp(c["generation"] | "", "3"));
    CHECK(!strcmp(c["selectionRevision"] | "", "7") && c["activeProfileId"].isNull());
    CHECK(c["petScore"].isNull());

    // A committed switch: the state a client reads afterwards matches the event it was sent.
    t.api.comp = Companion{true, 4242, 3, 8, 91, 63};
    t.rec.control.clear();
    t.event([&] { t.p.notifyProfileChanged(t.api.comp); });
    CHECK(t.rec.control.size() == 1);
    JsonDocument e = Rig::parse(t.rec.control[0]);
    CHECK(!strcmp(e["name"] | "", "profile.changed") && !strcmp(e["data"]["selectionRevision"] | "", "8"));
    CHECK(!strcmp(e["data"]["activeProfileId"] | "", "91") && !strcmp(e["data"]["generation"] | "", "3"));
    r = t.send(cmd("device.getState", "{}", "q2", "query"));
    CHECK(!strcmp(r["data"]["companion"]["activeProfileId"] | "", "91") &&
          !strcmp(r["data"]["companion"]["selectionRevision"] | "", "8"));
    CHECK(r["data"]["companion"]["petScore"] == 63);
    // Disconnect forgets the handshake: no events until the next hello.
    t.p.onDisconnect();
    t.rec.control.clear();
    t.p.notifyProfileChanged(t.api.comp);
    CHECK(t.rec.control.empty());
}

static void free_ride_entry_and_exit()
{
    Rig t;
    JsonDocument r = t.send(cmd("activity.startFreeRide"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["activity"] | "", "freeRide"));
    t.api.startErr = Err::BUSY;
    r = t.send(cmd("activity.startFreeRide", "{}", "c2"));
    CHECK(r["ok"] == false && !strcmp(err(r), "BUSY") && r["error"]["retryable"] == false);
    r = t.send(cmd("activity.stopFreeRide", "{}", "c3"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["activity"] | "", "idle"));
    t.api.stopErr = Err::CONTROL_DENIED;
    r = t.send(cmd("activity.stopFreeRide", "{}", "c4"));
    CHECK(!strcmp(err(r), "CONTROL_DENIED"));
}

static void acquire_drive_release()
{
    Rig t;
    t.api.st.owner = Owner::REMOTE; t.api.st.activity = Activity::FREE_RIDE;
    JsonDocument r = t.send(cmd("control.acquire"));
    CHECK(r["ok"] == true && !strcmp(r["data"]["sessionId"] | "", "s17") && r["data"]["leaseMs"] == 300);
    CHECK(r["data"]["sessionIdleMs"] == 10000 && !strcmp(r["data"]["previousOwner"] | "", "remote"));

    t.send(R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":65535,"x":-1000,"y":1000}})");
    CHECK(t.api.drives == 1 && t.api.lastSession == 17 && t.api.lastSeq == 65535 && t.api.lastX == -1000 && t.api.lastY == 1000);
    t.send(R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"nope","seq":1,"x":5,"y":5}})");
    CHECK(t.api.drives == 2 && t.api.lastSession == 0); // the robot's gate refuses session 0

    r = t.send(R"({"v":1,"type":"cmd","id":"r0","name":"control.release","data":{"sessionId":"s99"}})");
    CHECK(!strcmp(err(r), "SESSION_EXPIRED"));
    t.api.st.remoteConnected = true;
    r = t.send(R"({"v":1,"type":"cmd","id":"r1","name":"control.release","data":{"sessionId":"s17"}})");
    CHECK(r["ok"] == true && !strcmp(r["data"]["owner"] | "", "remote") && !strcmp(r["data"]["activity"] | "", "idle"));

    t.api.acquireErr = Err::INVALID_STATE;
    r = t.send(cmd("control.acquire", "{}", "c9"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));
    t.api.acquireErr = Err::SAFETY_RESTRICTED;
    r = t.send(cmd("control.acquire", "{}", "c10"));
    CHECK(!strcmp(err(r), "SAFETY_RESTRICTED"));
}

static void invalid_drive_frames_never_reach_the_robot()
{
    Rig t;
    const char *bad[] = {
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":1001,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":0,"y":0.5}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":-1,"x":0,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":65536,"x":0,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":17,"seq":1,"x":0,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"seq":1,"x":0,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":"0","y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":null,"y":0}})",
        R"({"v":1,"type":"stream","name":"control.drive","data":{"sessionId":"s17","seq":1,"x":0,"y":0}}garbage)",
        R"({"v":1,"type":"stream","name":"control.drive","data":[]})",
    };
    for (const char *f : bad) t.p.onFrame(f, t.now);
    CHECK(t.api.drives == 0);
    CHECK(t.rec.control.empty()); // a bad stream frame gets no reply
}

static void feedback_commands()
{
    Rig t;
    JsonDocument r = t.send(cmd("feedback.honk"));
    CHECK(r["ok"] == true && t.api.lastDur == 200);
    r = t.send(cmd("feedback.honk", R"({"durationMs":300})", "c2"));
    CHECK(r["ok"] == true && t.api.lastDur == 300);
    r = t.send(cmd("feedback.honk", R"({"durationMs":49})", "c3"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.honks == 2);
    t.api.honkErr = Err::CONTROL_DENIED;
    r = t.send(cmd("feedback.honk", "{}", "c4"));
    CHECK(!strcmp(err(r), "CONTROL_DENIED"));
    t.api.ledErr = Err::OK;
    r = t.send(cmd("feedback.setLedColor", R"({"r":255,"g":128,"b":0})", "c5"));
    CHECK(r["ok"] == true && t.api.lastR == 255 && t.api.lastG == 128 && t.api.lastB == 0);
    r = t.send(cmd("feedback.setLedColor", R"({"r":256,"g":0,"b":0})", "c6"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.leds == 1);
    r = t.send(cmd("feedback.setLedColor", R"({"r":1,"g":2})", "c7"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
}

static const char *kHello12 = R"({"v":1,"type":"cmd","id":"h","name":"device.hello","data":{"client":{"name":"t","version":"1"},"protocol":{"major":1,"minor":2}}})";
static mission::RuleMissionView missionView()
{
    mission::RuleMissionView v;
    v.attemptId = 41; v.missionId = mission::MissionId::M3_4; v.seq = 7; v.player = mission::RulePlayer::APP;
    v.phase = mission::RulePhase::PICKING; v.scene = 3; v.goal = 3;
    return v;
}
static void rule_mission_commands()
{
    Rig t;
    // every action, in the order of RuleAction
    const char *actions[] = {"stop", "beep", "face", "spin", "back", "happy", "go"};
    for (int i = 0; i < 7; i++)
    {
        JsonDocument r = t.send(cmd("mission.setRule", (std::string(R"({"attemptId":"41","if":"objectInFront","then":")") + actions[i] + "\"}").c_str(), "r1"));
        CHECK(r["ok"] == true && t.api.lastRule == i + 1 && t.api.lastAttempt == 41);
    }
    const char *inputs[] = {"goOn", "changeRule", "yes", "no", "leave"};
    for (int i = 0; i < 5; i++)
    {
        JsonDocument r = t.send(cmd("mission.input", (std::string(R"({"attemptId":"4294967295","input":")") + inputs[i] + "\"}").c_str(), "i1"));
        CHECK(r["ok"] == true && (int)t.api.lastInput == i && t.api.lastAttempt == 4294967295u);
    }
    JsonDocument r = t.send(cmd("mission.join", R"({"attemptId":"41"})", "j1"));
    CHECK(r["ok"] == true && t.api.joins == 1);
    for (const char *bad : {R"({"attemptId":"41","if":"objectInFront","then":"dance"})", R"({"attemptId":"41","if":"lineSeen","then":"beep"})",
                            R"({"attemptId":"41","then":"beep"})", R"({"if":"objectInFront","then":"beep"})"})
    {
        r = t.send(cmd("mission.setRule", bad, "r2"));
        CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.rules == 7);
    }
    for (const char *bad : {R"({})", R"({"attemptId":41})", R"({"attemptId":"0"})", R"({"attemptId":"041"})", R"({"attemptId":"4x"})", R"({"attemptId":"-1"})", R"({"attemptId":"4294967296"})", R"({"attemptId":""})"})
    {
        r = t.send(cmd("mission.join", bad, "j2"));
        CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.joins == 1);
    }
    r = t.send(cmd("mission.input", R"({"attemptId":"41","input":"jump"})", "i2"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.inputs == 5);
    t.api.ruleErr = Err::INVALID_STATE; // another attempt, or not now
    r = t.send(cmd("mission.setRule", R"({"attemptId":"9","if":"objectInFront","then":"face"})", "r6"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));
    r = t.send(cmd("mission.join", R"({"attemptId":"9"})", "j3"));
    CHECK(!strcmp(err(r), "INVALID_STATE"));
}

static void rule_mission_state()
{
    // Advertised, and told, only to an app that plays the missions (minor 2): an older one refuses the hello.
    Rig old(false);
    old.api.rulesOn = true;
    JsonDocument r = old.send(kHello);
    CHECK(r["ok"] == true && !advertises(r, "mission.rule") && !old.p.appPlaysMissions());
    size_t n = old.rec.control.size();
    old.p.notifyMission(missionView());
    CHECK(old.rec.control.size() == n);

    Rig t(false);
    t.p.notifyMission(missionView());
    CHECK(t.rec.control.empty()); // before hello
    r = t.send(kHello12);
    CHECK(!advertises(r, "mission.rule")); // a robot that does not play them
    t.api.rulesOn = true;
    r = t.send(kHello12);
    CHECK(advertises(r, "mission.rule") && t.p.appPlaysMissions());
    r = t.send(cmd("mission.getState", "{}", "q1", "query"));
    CHECK(r["ok"] == true && r["data"]["mission"].isNull());
    t.api.missionOpen = true;
    t.api.view = missionView();
    r = t.send(cmd("mission.getState", "{}", "q2", "query"));
    JsonVariant m = r["data"]["mission"];
    CHECK(!strcmp(m["attemptId"] | "", "41") && !strcmp(m["missionId"] | "", "3.4") && !strcmp(m["scene"] | "", "cat") && m["rule"].isNull() && m["guardMs"].isNull() && m["wait"].isNull());
    // the event carries the same fields
    mission::RuleMissionView v = missionView();
    v.missionId = mission::MissionId::M3_5; v.scene = -1; v.phase = mission::RulePhase::RUNNING; v.rule = mission::RuleAction::GO;
    v.guarding = true; v.guardMs = 0; v.note = mission::RuleNote::SAVE_FAILED;
    n = t.rec.control.size();
    t.p.notifyMission(v);
    r = Rig::parse(t.rec.control[n]);
    CHECK(!strcmp(r["name"] | "", "mission.stateChanged") && !strcmp(r["data"]["rule"] | "", "go") && r["data"]["scene"].isNull());
    CHECK(r["data"]["guardMs"] == 0 && !r["data"]["guardMs"].isNull() && !strcmp(r["data"]["note"] | "", "saveFailed"));
    t.p.onDisconnect();
    CHECK(!t.p.appPlaysMissions());
}

static void telemetry_status_always_sensors_only_for_the_owner()
{
    Rig t;
    t.api.st = State{Activity::FREE_RIDE, Owner::REMOTE, true, 76, -1};
    JsonDocument r = t.send(cmd("telemetry.subscribe", R"({"groups":["status","sensors"]})"));
    CHECK(r["ok"] == true && r["data"]["granted"].size() == 1 && !strcmp(r["data"]["granted"][0] | "", "status"));
    CHECK(r["data"]["pending"].size() == 1 && !strcmp(r["data"]["pending"][0] | "", "sensors"));

    t.tick(0);
    CHECK(t.rec.stream.size() == 1 && t.rec.stream[0].first == 0); // status only
    JsonDocument s = Rig::parse(t.rec.stream[0].second);
    CHECK(!strcmp(s["name"] | "", "telemetry.status") && s["data"]["robotBatteryPct"] == 76 && s["data"]["remoteBatteryPct"].isNull());
    CHECK(s["data"]["seq"] == 0 && s["data"]["uptimeMs"] == t.now);
    CHECK(s["data"]["remoteBatteryAgeMs"].isNull()); // no report: no age
    t.tick(999);  CHECK(t.rec.stream.size() == 1);                 // 1 Hz
    t.tick(1);    CHECK(t.rec.stream.size() == 2);
    CHECK(Rig::parse(t.rec.stream[1].second)["data"]["seq"] == 1);
    t.api.st.remoteBatteryPct = 55; t.api.st.remoteBatteryAgeMs = 1800;
    t.tick(1000);
    s = Rig::parse(t.rec.stream.back().second);
    CHECK(s["data"]["remoteBatteryPct"] == 55 && s["data"]["remoteBatteryAgeMs"] == 1800);
    t.api.st.remoteBatteryPct = -1; t.api.st.remoteBatteryAgeMs = -1;
    t.rec.stream.erase(t.rec.stream.end() - 1);

    // the app takes control: the sensor group starts at once, at its own rate
    t.api.st.owner = Owner::APP;
    t.api.sample = SensorSample{245, false, true, 90, false, true};
    t.api.sample.ageMs = 37;
    t.tick(10);
    CHECK(t.rec.stream.size() == 3 && t.rec.stream[2].first == 1);
    JsonDocument q = Rig::parse(t.rec.stream[2].second);
    CHECK(q["data"]["distanceMm"] == 245 && q["data"]["distanceValid"] == true && q["data"]["obstacleFrontRight"] == true);
    CHECK(q["data"]["headingDeg"] == 90 && q["data"]["headingValid"] == true && q["data"]["touchActive"] == true);
    CHECK(q["data"]["sampleAgeMs"] == 37 && q["data"]["motionValid"] == true); // freshness and validity are reported
    t.tick(199);  CHECK(t.rec.stream.size() == 3);
    t.tick(1);    CHECK(t.rec.stream.size() == 4);

    // no echo, no magnetometer: null and not valid, never zero
    t.api.sample = SensorSample{};
    t.tick(200);
    q = Rig::parse(t.rec.stream.back().second);
    CHECK(q["data"]["distanceMm"].isNull() && q["data"]["distanceValid"] == false && q["data"]["headingDeg"].isNull() && q["data"]["headingValid"] == false);

    // no motion sensor: suddenMotion is flagged as not valid; a stale sample says how old it is
    t.api.sample.motionValid = false;
    t.api.sample.ageMs = 5000;
    t.tick(200);
    q = Rig::parse(t.rec.stream.back().second);
    CHECK(q["data"]["motionValid"] == false && q["data"]["sampleAgeMs"] == 5000);
    t.api.sample = SensorSample{};

    // the app lets go: sensors stop, and start at once again when it takes control back
    t.api.st.owner = Owner::REMOTE;
    const size_t n = t.rec.stream.size();
    t.tick(200); t.tick(200);
    for (size_t i = n; i < t.rec.stream.size(); i++) CHECK(t.rec.stream[i].first == 0);
    t.api.st.owner = Owner::APP;
    const size_t m = t.rec.stream.size();
    t.tick(1);
    CHECK(t.rec.stream.size() == m + 1 && t.rec.stream.back().first == 1);
}

static void subscribe_when_app_already_owns_and_unsubscribe()
{
    Rig t;
    t.api.st.owner = Owner::APP;
    JsonDocument r = t.send(cmd("telemetry.subscribe", R"({"groups":["sensors"]})"));
    CHECK(r["data"]["granted"].size() == 1 && r["data"]["pending"].size() == 0);
    t.tick(0);
    CHECK(t.rec.stream.size() == 1 && t.rec.stream[0].first == 1);
    r = t.send(cmd("telemetry.unsubscribe", R"({"groups":["sensors"]})", "c2"));
    CHECK(r["ok"] == true);
    t.tick(1000); t.tick(1000);
    CHECK(t.rec.stream.size() == 1);
    r = t.send(cmd("telemetry.subscribe", R"({"groups":[]})", "c3"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
    r = t.send(cmd("telemetry.subscribe", R"({"groups":["pet"]})", "c4"));
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
}

static void seq_wraps_and_nothing_streams_without_hello()
{
    Rig t(false);
    t.p.tick(100);
    CHECK(t.rec.stream.empty());
    Rig u;
    u.send(cmd("telemetry.subscribe", R"({"groups":["status"]})"));
    for (int i = 0; i < 65538; i++) u.p.tick(u.now += 1000);
    JsonDocument s = Rig::parse(u.rec.stream.back().second);
    CHECK(s["data"]["seq"] == 65537 % 65536);
}

static void events_only_after_hello_and_in_contract_shape()
{
    Rig t(false);
    t.p.notifyActivityChanged(Activity::FREE_RIDE);
    CHECK(t.rec.control.empty());
    Rig u;
    u.event([&] { u.p.notifyActivityChanged(Activity::FREE_RIDE); });
    u.event([&] { u.p.notifyOwnerChanged(Owner::APP, OwnerReason::ACQUIRED, 17); });
    u.event([&] { u.p.notifyOwnerChanged(Owner::REMOTE, OwnerReason::RELEASED, 0); });
    u.event([&] { u.p.notifyStopped(StopReason::LEASE_EXPIRED); });
    CHECK(u.rec.control.size() == 4);
    JsonDocument e = Rig::parse(u.rec.control[1]);
    CHECK(!strcmp(e["data"]["owner"] | "", "app") && !strcmp(e["data"]["sessionId"] | "", "s17"));
    e = Rig::parse(u.rec.control[2]);
    CHECK(e["data"]["sessionId"].isNull());
}

static void disconnect_forgets_handshake_and_subscriptions()
{
    Rig t;
    t.send(cmd("telemetry.subscribe", R"({"groups":["status"]})"));
    t.p.onDisconnect();
    CHECK(!t.p.handshakeDone());
    t.tick(5000);
    CHECK(t.rec.stream.empty());
}

static void unknown_and_malformed_frames()
{
    Rig t;
    JsonDocument r = t.send(R"({"v":1,"type":"cmd","id":"x","name":"game_start","data":{}})");
    CHECK(!strcmp(err(r), "UNKNOWN_COMMAND"));
    r = t.send(R"({"v":2,"type":"cmd","id":"x","name":"control.stop","data":{}})");
    CHECK(!strcmp(err(r), "INVALID_MESSAGE") && t.api.stops == 0);
    t.p.onFrame("{broken", t.now);
    t.p.onFrame("[]", t.now);
    t.p.onFrame("", t.now);
    t.p.onFrame(nullptr, t.now);
    t.p.onFrame(R"({"v":1,"type":"cmd","name":"control.stop","data":{}})", t.now); // no id: cannot be answered
    t.p.onFrame(R"({"v":1,"type":"cmd","id":"x","name":"control.stop","data":{}} {"v":1})", t.now);   // two objects
    t.p.onFrame(R"({"v":1,"type":"cmd","id":"x","name":"control.stop","data":{}}x)", t.now);          // trailing bytes
    t.p.onFrame(R"({"v":1,"type":"cmd","id":"x","name":"control.stop","data":{"a":"}{"}} )", t.now);  // braces in a string are fine
    CHECK(t.api.stops == 1 && t.rec.control.size() == 3);
    t.p.onFrame(R"({"v":1,"type":"res","id":"x","ok":true,"data":{}})", t.now);    // the app does not send these
    CHECK(t.rec.control.size() == 3);
    r = t.send(R"({"v":1,"type":"cmd","id":"x","name":"device.getState","data":{}})"); // wrong type for the name
    CHECK(!strcmp(err(r), "INVALID_MESSAGE"));
}

// ------------------------------------------------------------------ shared fixtures
static std::string slurp(const std::string &path)
{
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void fixtures(const std::string &dir)
{
    JsonDocument reg, valid, invalid;
    CHECK(!deserializeJson(reg, slurp(dir + "/product/messages.json")));
    CHECK(!deserializeJson(valid, slurp(dir + "/fixtures/valid.json")));
    CHECK(!deserializeJson(invalid, slurp(dir + "/fixtures/invalid.json")));

    auto fromApp = [&](const char *name) {
        for (JsonObject m : reg["messages"].as<JsonArray>())
            if (!strcmp(m["name"] | "", name))
                return !strcmp(m["from"] | "", "app");
        return false;
    };
    auto frameText = [](JsonObject it) {
        if (it["raw"].is<const char *>())
        {
            std::string raw = it["raw"].as<const char *>();
            return raw == "@OVERSIZE" ? std::string(513, 'x') : raw;
        }
        std::string s;
        serializeJson(it["frame"], s);
        return s;
    };

    // This engine implements P2. The registry checker validates forward fixtures
    // until the P3 handlers and authorization are wired into a runtime suite.
    // 0.6.0 (missions from the app) is implemented except mission.start.
    auto futureFixture = [](JsonObject fixture) {
        const char *since = fixture["since"] | "";
        return *since && (strcmp(since, "0.6.0") || !strcmp(fixture["frame"]["name"] | "", "mission.start"));
    };
    int accepted = 0, rejected = 0;
    {
        // every valid frame the app can send is understood: no INVALID_MESSAGE / UNKNOWN_COMMAND
        Rig t;
        for (JsonObject it : valid.as<JsonArray>())
        {
            if (futureFixture(it) || it["to"].is<const char *>() || !fromApp(it["frame"]["name"] | ""))
                continue;
            const size_t before = t.rec.control.size();
            t.p.onFrame(frameText(it).c_str(), t.now);
            for (size_t i = before; i < t.rec.control.size(); i++)
            {
                JsonDocument d = Rig::parse(t.rec.control[i]);
                const char *code = d["error"]["code"] | "";
                if (!strcmp(code, "INVALID_MESSAGE") || !strcmp(code, "UNKNOWN_COMMAND"))
                {
                    printf("FAIL valid fixture refused: %s\n", (const char *)(it["note"] | "?"));
                    failures++;
                }
            }
            accepted++;
        }
    }
    {
        // every invalid frame is refused or dropped, and nothing reaches the robot
        for (JsonObject it : invalid.as<JsonArray>())
        {
            if (futureFixture(it) || it["to"].is<const char *>())
                continue; // a response fixture, checked by the contract checker
            Rig t;
            t.p.onFrame(frameText(it).c_str(), t.now);
            const FakeApi &a = t.api;
            const bool touched = a.starts || a.stopFreeRides || a.acquires || a.releases || a.drives || a.stops || a.honks || a.leds || a.rules || a.joins || a.inputs;
            bool badReply = false;
            for (const std::string &f : t.rec.control)
            {
                JsonDocument d = Rig::parse(f);
                const char *code = d["error"]["code"] | "";
                if (d["ok"] != false || (strcmp(code, "INVALID_MESSAGE") && strcmp(code, "UNKNOWN_COMMAND")))
                    badReply = true;
            }
            if (touched || badReply)
            {
                printf("FAIL invalid fixture accepted: %s\n", (const char *)(it["note"] | "?"));
                failures++;
            }
            rejected++;
        }
    }
    CHECK(accepted >= 14 && rejected >= 20); // a sanity floor: the fixtures were really exercised
    printf("fixtures: %d valid frames understood, %d invalid refused\n", accepted, rejected);
}

int main(int argc, char **argv)
{
    const std::string dir = argc > 1 ? argv[1] : "../../../../contracts";
    before_hello_only_stop_works(); hello_negotiates_version(); get_state_reports_the_robot();
    companion_capability_state_and_change_event();
    link_capability_only_when_ready(); begin_link_replies_and_maps_errors();
    link_replies_validates_and_maps_errors(); link_waits_for_the_save_and_announces_a_new_selection();
    sync_capability_only_when_ready(); sync_begin_replies_and_validates(); sync_page_finish_and_ack();
    vital_empty_and_unchanged_sync(); vital_incomplete_reconnect_and_later_sync();
    vital_explicit_status_is_atomic_and_capability_scoped(); vital_status_fields_and_freshness();
    free_ride_entry_and_exit(); acquire_drive_release(); invalid_drive_frames_never_reach_the_robot();
    feedback_commands(); rule_mission_commands(); rule_mission_state(); telemetry_status_always_sensors_only_for_the_owner();
    subscribe_when_app_already_owns_and_unsubscribe(); seq_wraps_and_nothing_streams_without_hello();
    events_only_after_hello_and_in_contract_shape(); disconnect_forgets_handshake_and_subscriptions();
    unknown_and_malformed_frames(); fixtures(dir);

    // A fixed scripted session whose every robot frame is checked by the contract checker.
    if (argc > 2)
    {
        Rig t;
        t.api.st = State{Activity::IDLE, Owner::REMOTE, true, 80, 60};
        t.send(cmd("device.getState", "{}", "q1", "query"));
        t.send(cmd("telemetry.subscribe", R"({"groups":["status","sensors"]})", "t1"));
        t.send(cmd("activity.startFreeRide", "{}", "f1"));
        t.send(cmd("control.acquire", "{}", "a1"));
        t.send(cmd("feedback.honk", R"({"durationMs":300})", "k1"));
        t.send(cmd("feedback.setLedColor", R"({"r":1,"g":2,"b":3})", "l1"));
        t.api.rulesOn = true;
        t.send(kHello12);
        t.send(cmd("mission.setRule", R"({"attemptId":"41","if":"objectInFront","then":"beep"})", "m1"));
        t.send(cmd("mission.join", R"({"attemptId":"41"})", "m2"));
        t.send(cmd("mission.input", R"({"attemptId":"41","input":"goOn"})", "m3"));
        t.send(cmd("mission.getState", "{}", "m4", "query"));
        t.api.missionOpen = true;
        t.api.view = missionView();
        t.send(cmd("mission.getState", "{}", "m5", "query"));
        // every word the robot can say, checked against the contract
        for (int i = 0; i < 12; i++)
        {
            mission::RuleMissionView v = missionView();
            v.missionId = static_cast<mission::MissionId>((int)mission::MissionId::M3_3 + i % 3);
            v.player = static_cast<mission::RulePlayer>(i % 3);
            v.phase = static_cast<mission::RulePhase>(i % 9);
            v.rule = static_cast<mission::RuleAction>(i % 8);
            v.scene = (int8_t)(i % 6 - 1);
            v.wait = static_cast<mission::RuleWait>(i % 6);
            v.note = static_cast<mission::RuleNote>(i);
            v.guarding = i % 2; v.guardMs = 4294967295u;
            t.event([&] { t.p.notifyMission(v); });
        }
        t.event([&] { t.p.notifyOwnerChanged(Owner::APP, OwnerReason::ACQUIRED, 17); });
        t.tick(0); t.tick(300); t.tick(1000);
        t.api.sample = SensorSample{};
        t.tick(1000);
        t.send(cmd("control.stop", "{}", "s1"));
        t.event([&] { t.p.notifyStopped(StopReason::STOP); });
        t.send(R"({"v":1,"type":"cmd","id":"r1","name":"control.release","data":{"sessionId":"s17"}})");
        t.send(R"({"v":1,"type":"cmd","id":"r2","name":"control.release","data":{"sessionId":"s17"}})");
        t.api.startErr = Err::BUSY;
        t.send(cmd("activity.startFreeRide", "{}", "f2"));
        t.send(cmd("telemetry.unsubscribe", R"({"groups":["sensors"]})", "u1"));
        t.event([&] { t.p.notifyActivityChanged(Activity::IDLE); });
        t.api.comp = Companion{true, 4242, 3, 9, 91};
        t.send(cmd("device.getState", "{}", "q9", "query"));
        t.event([&] { t.p.notifyProfileChanged(t.api.comp); });
        FakePort port;
        t.api.port = &port;
        t.send(cmd("profile.beginLink", "{}", "b1"));
        t.send(linkCmd("lk1"));
        port.commitStatus = LinkStatus::CARD_CHANGED;
        t.send(linkCmd("lk2"));
        FakeSync sp;
        t.api.sync = &sp;
        t.send(q("sync.begin", R"({"generation":"5","cursors":[{"profileId":"11","revision":"9007199254740992"}]})", "sb1"));
        t.send(q("sync.page", R"({"syncId":"3","profileId":"11","index":0})", "sp1"));
        t.send(cmd("sync.finish", R"({"syncId":"3"})", "sf1"));
        t.send(cmd("sync.ackCloud", R"({"generation":"5","profileId":"11","throughRevision":"9007199254740994"})", "sa1"));
        sp.status = SyncStatus::TRANSFER_EXPIRED;
        t.send(q("sync.page", R"({"syncId":"3","profileId":"11","index":0})", "sp2"));
        for (JsonVariant frame : vitalFrames.as<JsonArray>()) t.emitted.add(frame);
        std::string out;
        serializeJson(t.emitted, out);
        std::ofstream(argv[2]) << out;
    }

    printf(failures ? "product protocol: %d FAILED\n" : "product protocol OK\n", failures);
    return failures ? 1 : 0;
}
