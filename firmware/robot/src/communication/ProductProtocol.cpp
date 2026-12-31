#include "ProductProtocol.h"
#ifdef ELXIE_SYNC_FIXTURE
#include "../fixture/FixtureSync.h"
#endif
#include "FrameQueue.h"

#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>

namespace product
{
namespace
{
const char *activityName(Activity a)
{
    switch (a)
    {
    case Activity::FREE_RIDE: return "freeRide";
    case Activity::GAME: return "game";
    case Activity::BLOCKS: return "blocks";
    case Activity::PAIRING: return "pairing";
    default: return "idle";
    }
}

const char *ownerName(Owner o)
{
    switch (o)
    {
    case Owner::REMOTE: return "remote";
    case Owner::APP: return "app";
    default: return "none";
    }
}

const char *ownerReasonName(OwnerReason r)
{
    switch (r)
    {
    case OwnerReason::ACQUIRED: return "acquired";
    case OwnerReason::RELEASED: return "released";
    case OwnerReason::DISCONNECTED: return "disconnected";
    case OwnerReason::SESSION_EXPIRED: return "sessionExpired";
    default: return "remoteLink";
    }
}

const char *stopReasonName(StopReason r)
{
    switch (r)
    {
    case StopReason::LEASE_EXPIRED: return "leaseExpired";
    case StopReason::RELEASED: return "released";
    case StopReason::DISCONNECTED: return "disconnected";
    case StopReason::SESSION_EXPIRED: return "sessionExpired";
    default: return "stop";
    }
}

const char *errName(Err e)
{
    switch (e)
    {
    case Err::INVALID_STATE: return "INVALID_STATE";
    case Err::BUSY: return "BUSY";
    case Err::CONTROL_DENIED: return "CONTROL_DENIED";
    case Err::SAFETY_RESTRICTED: return "SAFETY_RESTRICTED";
    case Err::SESSION_EXPIRED: return "SESSION_EXPIRED";
    default: return "INVALID_MESSAGE";
    }
}

const char *linkStatusName(LinkStatus s)
{
    switch (s)
    {
    case LinkStatus::BUSY: return "BUSY";
    case LinkStatus::CARD_NOT_PRESENT: return "CARD_NOT_PRESENT";
    case LinkStatus::CARD_CHANGED: return "CARD_CHANGED";
    case LinkStatus::CARD_IN_USE: return "CARD_IN_USE";
    case LinkStatus::LINK_EXPIRED: return "LINK_EXPIRED";
    case LinkStatus::PROFILE_LIMIT: return "PROFILE_LIMIT";
    case LinkStatus::INVALID_PROFILE: return "INVALID_PROFILE";
    case LinkStatus::STORAGE_FAILURE: return "STORAGE_FAILURE";
    default: return "INVALID_STATE";
    }
}

// Characters, not bytes: the contract limit counts what the child typed. -1 = too long to store.
int utf8Length(const char *s)
{
    if (strlen(s) > 64)
        return -1;
    int n = 0;
    for (; *s; s++)
        if ((static_cast<unsigned char>(*s) & 0xC0) != 0x80)
            n++;
    return n;
}

std::string idString(uint64_t v) { return std::to_string((unsigned long long)v); }

std::string sessionString(uint16_t id) { return "s" + std::to_string((unsigned)id); }

// "s17" -> 17. Anything else is 0 = no session, which the robot never accepts.
uint16_t parseSession(const char *s)
{
    if (!s || s[0] != 's' || s[1] < '0' || s[1] > '9')
        return 0;
    char *end = nullptr;
    const unsigned long v = strtoul(s + 1, &end, 10);
    return (*end == '\0' && v > 0 && v <= 0xFFFF) ? (uint16_t)v : 0;
}

// A frame is exactly one JSON object: nothing but whitespace may follow its closing brace
// (the JSON parser itself stops after the first value and ignores the rest).
bool singleObject(const char *t)
{
    while (*t == ' ' || *t == '\t')
        t++;
    if (*t != '{')
        return false;
    int depth = 0;
    bool inString = false;
    for (; *t; t++)
    {
        const char c = *t;
        if (inString)
        {
            if (c == '\\' && t[1])
                t++;
            else if (c == '"')
                inString = false;
        }
        else if (c == '"')
            inString = true;
        else if (c == '{' || c == '[')
            depth++;
        else if (c == '}' || c == ']')
        {
            if (--depth == 0)
            {
                for (t++; *t; t++)
                    if (*t != ' ' && *t != '\t' && *t != '\r' && *t != '\n')
                        return false;
                return true;
            }
        }
    }
    return false;
}

std::string dump(const JsonDocument &doc)
{
    std::string out;
    serializeJson(doc, out);
    return out;
}

// ---- field checks. A value is accepted only if it has the exact type (an integer is not a float).
bool intIn(JsonVariantConst v, int32_t lo, int32_t hi, int32_t &out)
{
    if (!v.is<int32_t>())
        return false;
    const int32_t x = v.as<int32_t>();
    if (x < lo || x > hi)
        return false;
    out = x;
    return true;
}

bool strIn(JsonVariantConst v, size_t minLen, size_t maxLen, const char *&out)
{
    if (!v.is<const char *>())
        return false;
    const char *s = v.as<const char *>();
    const size_t n = strlen(s);
    if (n < minLen || n > maxLen)
        return false;
    out = s;
    return true;
}

// Canonical decimal text of an unsigned integer: no sign, no leading zeros, fits `bits`.
bool parseUnsigned(const char *s, unsigned bits, uint64_t &out)
{
    const size_t n = strlen(s);
    if (n == 0 || n > 20 || (s[0] == '0' && n > 1))
        return false;
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (s[i] < '0' || s[i] > '9')
            return false;
        const uint64_t d = (uint64_t)(s[i] - '0');
        if (v > (UINT64_MAX - d) / 10)
            return false;
        v = v * 10 + d;
    }
    if (bits < 64 && v >> bits)
        return false;
    out = v;
    return true;
}

const char *syncStatusName(SyncStatus s)
{
    switch (s)
    {
    case SyncStatus::INVALID_MESSAGE: return "INVALID_MESSAGE";
    case SyncStatus::INVALID_PROFILE: return "INVALID_PROFILE";
    case SyncStatus::BUSY: return "BUSY";
    case SyncStatus::STORAGE_FAILURE: return "STORAGE_FAILURE";
    case SyncStatus::TRANSFER_EXPIRED: return "TRANSFER_EXPIRED";
    default: return "INVALID_STATE";
    }
}

enum Group : uint8_t { G_STATUS = 1, G_SENSORS = 2 };

// groups: non-empty array of "status" / "sensors"
bool parseGroups(JsonVariantConst v, uint8_t &mask)
{
    if (!v.is<JsonArrayConst>())
        return false;
    JsonArrayConst a = v.as<JsonArrayConst>();
    if (a.size() == 0)
        return false;
    mask = 0;
    for (JsonVariantConst g : a)
    {
        const char *s = nullptr;
        if (!strIn(g, 1, 16, s))
            return false;
        if (!strcmp(s, "status"))
            mask |= G_STATUS;
        else if (!strcmp(s, "sensors"))
            mask |= G_SENSORS;
        else
            return false;
    }
    return true;
}

void addGroups(JsonArray a, uint8_t mask)
{
    if (mask & G_STATUS)
        a.add("status");
    if (mask & G_SENSORS)
        a.add("sensors");
}

// ---- missions 3.3-3.5: the contract's words, in the order of the enums in RuleMissionView.h
const char *const kRuleActions[] = {"stop", "beep", "face", "spin", "back", "happy", "go"}; // RuleAction 1..7
const char *const kMissionInputs[] = {"goOn", "changeRule", "yes", "no", "leave"};
const char *const kPlayers[] = {"none", "app", "remote"};
const char *const kPhases[] = {"inviting", "picking", "running", "waiting", "result", "asking", "saving", "done", "ended"};
const char *const kScenes[] = {"monster", "rock", "friend", "cat", "clearRoad"};
const char *const kWaits[] = {"tooClose", "nobodyThere", "lifted", "stopped", "appLost"}; // RuleWait 1..5
const char *const kNotes[] = {"none", "ruleAccepted", "ruleRefused", "worked", "justForFun", "blocked", "sceneSolved",
                              "sceneWrong", "keepClear", "starLater", "starEarned", "saveFailed"};
static_assert(sizeof kRuleActions / sizeof *kRuleActions == mission::RULE_ACTION_MAX, "every rule action has a word");
static_assert(sizeof kScenes / sizeof *kScenes == mission::SCENE_COUNT, "every scene has a word");

template <size_t N> int indexOf(const char *const (&words)[N], const char *word)
{
    for (size_t i = 0; i < N; i++)
        if (!strcmp(words[i], word))
            return (int)i;
    return -1;
}

// An attempt id as the robot sends it: decimal, no leading zero, 1..2^32-1.
bool attemptIn(JsonVariantConst v, uint32_t &out)
{
    const char *s = nullptr;
    if (!strIn(v, 1, 10, s) || *s == '0')
        return false;
    uint64_t n = 0;
    for (; *s; s++)
    {
        if (*s < '0' || *s > '9')
            return false;
        n = n * 10 + (uint64_t)(*s - '0');
    }
    if (n > UINT32_MAX)
        return false;
    out = (uint32_t)n;
    return true;
}

void addMission(JsonObject x, const mission::RuleMissionView &v)
{
    static const char *const kIds[] = {"3.3", "3.4", "3.5"};
    x["attemptId"] = idString(v.attemptId);
    x["missionId"] = kIds[(uint8_t)v.missionId - (uint8_t)mission::MissionId::M3_3];
    x["seq"] = v.seq;
    x["player"] = kPlayers[(uint8_t)v.player];
    x["phase"] = kPhases[(uint8_t)v.phase];
    x["rule"] = v.rule == mission::RuleAction::NONE ? nullptr : kRuleActions[(uint8_t)v.rule - 1];
    x["scene"] = v.scene < 0 ? nullptr : kScenes[v.scene];
    x["anotherIdea"] = v.anotherIdea;
    x["count"] = v.count;
    x["goal"] = v.goal;
    x["stars"] = v.stars;
    if (v.guarding)
        x["guardMs"] = v.guardMs;
    else
        x["guardMs"] = nullptr;
    x["wait"] = v.wait == mission::RuleWait::NONE ? nullptr : kWaits[(uint8_t)v.wait - 1];
    x["note"] = kNotes[(uint8_t)v.note];
}
} // namespace

void Protocol::begin(Api *api, Sink *sink)
{
    api_ = api;
    sink_ = sink;
    onDisconnect();
}

void Protocol::onDisconnect()
{
#ifdef ELXIE_SYNC_FIXTURE
    if (fixture_) fixture_->close();
#endif
    helloDone_ = false;
    clientMinor_ = 0;
    autoStatus_ = false;
    linkPending_ = false;
    syncStarted_ = false;
    if (api_ && api_->linkPort())
        api_->linkPort()->connectionClosed();
    if (api_ && api_->syncPort())
        api_->syncPort()->connectionClosed();
    subStatus_ = subSensors_ = false;
    statusStarted_ = sensorsStarted_ = sensorsWasOn_ = false;
}

void Protocol::onFrame(const char *text, uint32_t now)
{
    (void)now;
    if (!api_ || !sink_ || !text)
        return;

    JsonDocument doc;
    if (!singleObject(text) || deserializeJson(doc, text) || !doc.is<JsonObjectConst>())
        return; // not one JSON object: nothing to answer, no id to answer to

    const char *type = doc["type"].is<const char *>() ? doc["type"].as<const char *>() : "";
    const char *name = doc["name"].is<const char *>() ? doc["name"].as<const char *>() : "";
    const char *id = nullptr;
    if (!strIn(doc["id"], 1, 64, id))
        id = nullptr;

    auto reply = [&](bool ok, JsonDocument &out) {
        out["v"] = 1;
        out["type"] = "res";
        out["id"] = id;
        out["ok"] = ok;
        sink_->sendControl(dump(out));
    };
    auto fail = [&](const char *code) {
        if (!id)
            return; // cannot be correlated
        JsonDocument out;
        JsonObject e = out["error"].to<JsonObject>();
        e["code"] = code;
        e["retryable"] = false;
        reply(false, out);
    };
    auto failErr = [&](Err e) { fail(errName(e)); };

    if (!doc["v"].is<int>() || doc["v"].as<int>() != 1)
    {
        fail("INVALID_MESSAGE");
        return;
    }
    const bool isCmd = !strcmp(type, "cmd"), isQuery = !strcmp(type, "query"), isStream = !strcmp(type, "stream");
    if (!strcmp(type, "res") || !strcmp(type, "event"))
        return; // the app does not send these
    if (!isCmd && !isQuery && !isStream)
    {
        fail("INVALID_MESSAGE");
        return;
    }

    // name -> expected type
    enum { HELLO, GET_STATE, START_FR, STOP_FR, ACQUIRE, DRIVE, STOP, RELEASE, HONK, LED, MISSION_STATE, MISSION_JOIN, SET_RULE, MISSION_INPUT, SUB, UNSUB, BEGIN_LINK, LINK, SYNC_BEGIN, SYNC_PAGE, SYNC_FINISH, SYNC_ACK, NONE } op = NONE;
    char expect = 'c'; // c cmd, q query, s stream
    if (!strcmp(name, "device.hello")) op = HELLO;
    else if (!strcmp(name, "device.getState")) { op = GET_STATE; expect = 'q'; }
    else if (!strcmp(name, "activity.startFreeRide")) op = START_FR;
    else if (!strcmp(name, "activity.stopFreeRide")) op = STOP_FR;
    else if (!strcmp(name, "control.acquire")) op = ACQUIRE;
    else if (!strcmp(name, "control.drive")) { op = DRIVE; expect = 's'; }
    else if (!strcmp(name, "control.stop")) op = STOP;
    else if (!strcmp(name, "control.release")) op = RELEASE;
    else if (!strcmp(name, "feedback.honk")) op = HONK;
    else if (!strcmp(name, "feedback.setLedColor")) op = LED;
    else if (!strcmp(name, "mission.getState")) { op = MISSION_STATE; expect = 'q'; }
    else if (!strcmp(name, "mission.join")) op = MISSION_JOIN;
    else if (!strcmp(name, "mission.setRule")) op = SET_RULE;
    else if (!strcmp(name, "mission.input")) op = MISSION_INPUT;
    else if (!strcmp(name, "profile.beginLink")) op = BEGIN_LINK;
    else if (!strcmp(name, "profile.link")) op = LINK;
    else if (!strcmp(name, "sync.begin")) { op = SYNC_BEGIN; expect = 'q'; }
    else if (!strcmp(name, "sync.page")) { op = SYNC_PAGE; expect = 'q'; }
    else if (!strcmp(name, "sync.finish")) op = SYNC_FINISH;
    else if (!strcmp(name, "sync.ackCloud")) op = SYNC_ACK;
    else if (!strcmp(name, "telemetry.subscribe")) op = SUB;
    else if (!strcmp(name, "telemetry.unsubscribe")) op = UNSUB;

#ifdef ELXIE_SYNC_FIXTURE
    const bool fixtureAck = !strcmp(name, "sync.fixture.ackLocal");
    const bool fixtureRead = !strcmp(name, "sync.fixture.begin") || !strcmp(name, "sync.fixture.page");
    if (fixture_ && (fixtureAck || fixtureRead))
    {
        if (!id || (fixtureAck ? !isCmd : !isQuery) || !doc["data"].is<JsonObjectConst>())
        {
            fail("INVALID_MESSAGE");
            return;
        }
        if (!helloDone_)
        {
            fail("INVALID_STATE");
            return;
        }
        JsonDocument out;
        auto response = out["data"].to<JsonObject>();
        const auto* error = fixture_->handle(name, doc["data"].as<JsonObjectConst>(), response, now);
        if (error) fail(error);
        else
        {
            out["v"] = 1;
            out["type"] = "res";
            out["id"] = id;
            out["ok"] = true;
            if (measureJson(out) + 1 <= TxFrameQueue::MAX_FRAME) sink_->sendControl(dump(out));
            else fail("INVALID_STATE");
        }
        return;
    }
#endif
    if (op == NONE)
    {
        if (!isStream)
            fail("UNKNOWN_COMMAND");
        return;
    }
    if ((expect == 'c' && !isCmd) || (expect == 'q' && !isQuery) || (expect == 's' && !isStream))
    {
        fail("INVALID_MESSAGE");
        return;
    }
    if (!isStream && !id)
        return;

    JsonVariantConst dataV = doc["data"];
    if (!dataV.is<JsonObjectConst>())
    {
        fail("INVALID_MESSAGE");
        return;
    }
    JsonObjectConst data = dataV.as<JsonObjectConst>();

    // Stop is always honoured; everything else waits for the handshake.
    if (op != HELLO && op != STOP && !helloDone_)
    {
        fail("INVALID_STATE");
        return;
    }

#ifdef ELXIE_SYNC_FIXTURE
    if (op != HELLO && op != GET_STATE && op != STOP && op != BEGIN_LINK && op != LINK &&
        op != SYNC_BEGIN && op != SYNC_PAGE && op != SYNC_FINISH && op != SYNC_ACK &&
        op != SUB && op != UNSUB)
    {
        if (!isStream) fail("CONTROL_DENIED");
        return;
    }
#endif
    switch (op)
    {
    case HELLO:
    {
        const char *s = nullptr;
        int32_t major = 0, minor = 0;
        JsonVariantConst client = data["client"], proto = data["protocol"];
        if (!client.is<JsonObjectConst>() || !strIn(client["name"], 0, 32, s) || !strIn(client["version"], 0, 16, s) ||
            !proto.is<JsonObjectConst>() || !intIn(proto["major"], 0, 255, major) || !intIn(proto["minor"], 0, 255, minor))
        {
            fail("INVALID_MESSAGE");
            return;
        }
        if (major != VERSION_MAJOR)
        {
            fail("VERSION_MISMATCH");
            return;
        }
        helloDone_ = true;
        clientMinor_ = (uint8_t)minor;
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        JsonObject p = d["protocol"].to<JsonObject>();
        p["major"] = VERSION_MAJOR;
        p["minor"] = VERSION_MINOR;
        d["firmware"] = api_->firmwareVersion();
        JsonArray caps = d["capabilities"].to<JsonArray>();
#ifdef ELXIE_SYNC_FIXTURE
        if (fixture_)
        {
            fixture_->hello();
            caps.add(fixture::kCapability);
        }
        if (api_->companion().available) {
            caps.add("profile.active");
            if (api_->linkPort() && api_->linkPort()->ready()) caps.add("profile.link");
            if (api_->syncPort() && api_->syncPort()->ready()) {
                caps.add("sync.progress");
                caps.add("telemetry.status");
                autoStatus_ = true;
            }
        }
#else
        caps.add("activity.freeRide");
        caps.add("control.app");
        caps.add("telemetry.status");
        caps.add("telemetry.sensors");
        caps.add("feedback.honk");
        caps.add("feedback.led");
        if (api_->missionRules() && appPlaysMissions()) // older apps refuse a capability they do not know
            caps.add("mission.rule");
        if (api_->companion().available)
            caps.add("profile.active");
        if (api_->linkPort() && api_->linkPort()->ready())
            caps.add("profile.link");
        if (api_->syncPort() && api_->syncPort()->ready())
        {
            caps.add("sync.progress");
            autoStatus_ = true;
        }
#endif
        reply(true, out);
        return;
    }
    case GET_STATE:
    {
        const State st = api_->state();
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        d["activity"] = activityName(st.activity);
        d["owner"] = ownerName(st.owner);
        d["remoteConnected"] = st.remoteConnected;
        d["robotBatteryPct"] = st.robotBatteryPct;
        if (st.remoteBatteryPct >= 0)
            d["remoteBatteryPct"] = st.remoteBatteryPct;
        else
            d["remoteBatteryPct"] = nullptr;
        const Companion c = api_->companion();
        if (c.available)
        {
            JsonObject x = d["companion"].to<JsonObject>();
            x["robotId"] = idString(c.robotId);
            x["name"] = api_->deviceName();
            x["generation"] = idString(c.generation);
            x["selectionRevision"] = idString(c.selectionRevision);
            if (c.activeProfileId)
                x["activeProfileId"] = idString(c.activeProfileId);
            else
                x["activeProfileId"] = nullptr;
            if (c.petScore >= 0)
                x["petScore"] = c.petScore;
            else
                x["petScore"] = nullptr;
        }
        reply(true, out);
        return;
    }
    case BEGIN_LINK:
    {
        LinkPort *port = api_->linkPort();
        if (!port || !port->ready())
        {
            fail("INVALID_STATE");
            return;
        }
        std::string linkId, cardId;
        const LinkStatus ls = port->begin(linkId, cardId);
        if (ls != LinkStatus::OK)
        {
            fail(linkStatusName(ls));
            return;
        }
        JsonDocument out;
        out["data"]["linkId"] = linkId;
        out["data"]["cardId"] = cardId;
        reply(true, out);
        return;
    }
    case LINK:
    {
        LinkPort *port = api_->linkPort();
        const char *lid = nullptr, *pid = nullptr, *nm = nullptr;
        if (!strIn(data["linkId"], 1, 36, lid) || !strIn(data["profileId"], 1, 36, pid) ||
            !strIn(data["name"], 1, 64, nm) || utf8Length(nm) < 1 || utf8Length(nm) > 14)
        {
            fail("INVALID_MESSAGE");
            return;
        }
        if (!port || !port->ready())
        {
            fail("INVALID_STATE");
            return;
        }
        if (linkPending_)
        {
            fail("BUSY");
            return;
        }
        std::string outProfile, outCard;
        const Companion before = api_->companion();
        const LinkStatus ls = port->commit(lid, pid, nm, outProfile, outCard);
        if (ls == LinkStatus::PENDING)
        {
            linkPending_ = true;
            linkReqId_ = id;
            linkLinkId_ = lid;
            linkProfileId_ = pid;
            linkName_ = nm;
            linkCompanionBefore_ = before;
            return;
        }
        linkCompanionBefore_ = before;
        linkReqId_ = id;
        finishLink(ls, outProfile, outCard);
        return;
    }
    case START_FR:
    case STOP_FR:
    {
        Activity now2 = Activity::IDLE;
        const Err e = op == START_FR ? api_->startFreeRide(now2) : api_->stopFreeRide(now2);
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        out["data"]["activity"] = activityName(now2);
        reply(true, out);
        return;
    }
    case ACQUIRE:
    {
        AcquireResult r;
        const Err e = api_->acquireControl(r);
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        d["sessionId"] = sessionString(r.sessionId);
        d["leaseMs"] = r.leaseMs;
        d["sessionIdleMs"] = r.sessionIdleMs;
        d["previousOwner"] = ownerName(r.previousOwner);
        reply(true, out);
        return;
    }
    case DRIVE:
    {
        const char *sid = nullptr;
        int32_t seq = 0, x = 0, y = 0;
        if (!strIn(data["sessionId"], 1, 16, sid) || !intIn(data["seq"], 0, 65535, seq) ||
            !intIn(data["x"], -1000, 1000, x) || !intIn(data["y"], -1000, 1000, y))
            return; // an invalid drive frame is dropped: it must never move the robot
        api_->drive(parseSession(sid), (uint16_t)seq, (int16_t)x, (int16_t)y);
        return;
    }
    case STOP:
    {
        api_->stop();
        JsonDocument out;
        out["data"].to<JsonObject>();
        reply(true, out);
        return;
    }
    case RELEASE:
    {
        const char *sid = nullptr;
        if (!strIn(data["sessionId"], 1, 16, sid))
        {
            fail("INVALID_MESSAGE");
            return;
        }
        Owner owner = Owner::NONE;
        Activity activity = Activity::IDLE;
        const Err e = api_->releaseControl(parseSession(sid), owner, activity);
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        out["data"]["owner"] = ownerName(owner);
        out["data"]["activity"] = activityName(activity);
        reply(true, out);
        return;
    }
    case HONK:
    {
        int32_t ms = 200;
        if (!data["durationMs"].isNull() && !intIn(data["durationMs"], 50, 1000, ms))
        {
            fail("INVALID_MESSAGE");
            return;
        }
        const Err e = api_->honk((uint16_t)ms);
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        out["data"].to<JsonObject>();
        reply(true, out);
        return;
    }
    case LED:
    {
        int32_t r = 0, g = 0, b = 0;
        if (!intIn(data["r"], 0, 255, r) || !intIn(data["g"], 0, 255, g) || !intIn(data["b"], 0, 255, b))
        {
            fail("INVALID_MESSAGE");
            return;
        }
        const Err e = api_->setLedColor((uint8_t)r, (uint8_t)g, (uint8_t)b);
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        out["data"].to<JsonObject>();
        reply(true, out);
        return;
    }
    case MISSION_STATE:
    {
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        mission::RuleMissionView view;
        if (api_->ruleMission(view))
            addMission(d["mission"].to<JsonObject>(), view);
        else
            d["mission"] = nullptr;
        reply(true, out);
        return;
    }
    case MISSION_JOIN:
    case SET_RULE:
    case MISSION_INPUT:
    {
        uint32_t attempt = 0;
        const char *cond = nullptr, *word = nullptr;
        int choice = 0;
        bool good = attemptIn(data["attemptId"], attempt);
        if (op == SET_RULE) // "IF <condition> THEN <action>". One condition so far.
            good = good && strIn(data["if"], 1, 24, cond) && !strcmp(cond, "objectInFront") && strIn(data["then"], 1, 8, word) &&
                   (choice = indexOf(kRuleActions, word)) >= 0;
        else if (op == MISSION_INPUT)
            good = good && strIn(data["input"], 1, 12, word) && (choice = indexOf(kMissionInputs, word)) >= 0;
        if (!good)
        {
            fail("INVALID_MESSAGE");
            return;
        }
        const Err e = op == MISSION_JOIN ? api_->joinMission(attempt)
                      : op == SET_RULE   ? api_->setMissionRule(attempt, static_cast<mission::RuleAction>(choice + 1))
                                         : api_->missionInput(attempt, static_cast<mission::RuleInput>(choice));
        if (e != Err::OK)
        {
            failErr(e);
            return;
        }
        JsonDocument out;
        out["data"].to<JsonObject>();
        reply(true, out);
        return;
    }
    case SYNC_BEGIN:
    case SYNC_PAGE:
    case SYNC_FINISH:
    case SYNC_ACK:
    {
        SyncPort *port = api_->syncPort();
        if (!port || !port->ready())
        {
            fail("INVALID_STATE");
            return;
        }
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        const char *s = nullptr;
        SyncStatus st = SyncStatus::OK;
        if (op == SYNC_BEGIN)
        {
            bool hasGen = false;
            uint64_t gen = 0;
            JsonVariantConst g = data["generation"];
            JsonVariantConst cs = data["cursors"];
            SyncCursorIn cur[2];
            uint8_t n = 0;
            bool ok = cs.is<JsonArrayConst>() && cs.as<JsonArrayConst>().size() <= 2 && !g.isUnbound();
            if (ok && !g.isNull())
            {
                ok = strIn(g, 1, 20, s) && parseUnsigned(s, 64, gen);
                hasGen = ok;
            }
            if (ok)
                for (JsonVariantConst c : cs.as<JsonArrayConst>())
                {
                    uint64_t pid = 0, rev = 0;
                    const char *ps = nullptr, *rs = nullptr;
                    if (!c.is<JsonObjectConst>() || !strIn(c["profileId"], 1, 36, ps) || !strIn(c["revision"], 1, 20, rs) ||
                        !parseUnsigned(rs, 64, rev))
                    {
                        ok = false;
                        break;
                    }
                    // A profile ID the robot could never have issued is outside the roster.
                    if (!parseUnsigned(ps, 32, pid) || !pid)
                    {
                        fail("INVALID_PROFILE");
                        return;
                    }
                    cur[n++] = {(uint32_t)pid, rev};
                }
            if (!ok || (!hasGen && n))
            {
                fail("INVALID_MESSAGE");
                return;
            }
            SyncManifest m;
            st = port->begin(hasGen, gen, cur, n, m);
            if (st == SyncStatus::OK)
            {
                d["syncId"] = idString(m.syncId);
                d["generation"] = idString(m.generation);
                d["throughRevision"] = idString(m.throughRevision);
                JsonArray ps = d["profiles"].to<JsonArray>();
                for (uint8_t i = 0; i < m.profileCount; i++)
                {
                    JsonObject x = ps.add<JsonObject>();
                    x["profileId"] = idString(m.profiles[i].profileId);
                    x["mode"] = m.profiles[i].snapshot ? "snapshot" : "delta";
                    x["recordCount"] = m.profiles[i].recordCount;
                    JsonArray u = x["unlockedAdventures"].to<JsonArray>();
                    for (uint8_t k = 0; k < m.profiles[i].unlockedCount; k++)
                        u.add(m.profiles[i].unlockedAdventures[k]);
                }
            }
        }
        else if (op == SYNC_PAGE)
        {
            const char *sid = nullptr, *pid = nullptr;
            int32_t index = 0;
            if (!strIn(data["syncId"], 1, 36, sid) || !strIn(data["profileId"], 1, 36, pid) ||
                !intIn(data["index"], 0, 65534, index))
            {
                fail("INVALID_MESSAGE");
                return;
            }
            uint64_t sync = 0, prof = 0;
            if (!parseUnsigned(sid, 32, sync) || !sync)
            {
                fail("TRANSFER_EXPIRED"); // not an ID this robot issued
                return;
            }
            if (!parseUnsigned(pid, 32, prof) || !prof)
            {
                fail("INVALID_PROFILE");
                return;
            }
            SyncRecord r;
            st = port->page((uint32_t)sync, (uint32_t)prof, (uint32_t)index, r);
            if (st == SyncStatus::OK)
            {
                d["syncId"] = sid;
                d["profileId"] = pid;
                d["index"] = index;
                JsonObject rec = d["record"].to<JsonObject>();
                rec["missionId"] = r.missionId;
                rec["revision"] = idString(r.revision);
                rec["bestStars"] = r.bestStars;
                JsonObject o = rec["objectives"].to<JsonObject>();
                o["completion"] = r.completion;
                o["anotherApproach"] = r.anotherApproach;
                o["bonus"] = r.bonus;
            }
        }
        else if (op == SYNC_FINISH)
        {
            uint64_t sync = 0;
            if (!strIn(data["syncId"], 1, 36, s))
            {
                fail("INVALID_MESSAGE");
                return;
            }
            if (!parseUnsigned(s, 32, sync) || !sync)
            {
                fail("TRANSFER_EXPIRED");
                return;
            }
            st = port->finish((uint32_t)sync);
            if (st == SyncStatus::OK)
                d["statusStreaming"] = true;
        }
        else
        {
            const char *gs = nullptr, *ps = nullptr, *rs = nullptr;
            uint64_t gen = 0, prof = 0, rev = 0;
            if (!strIn(data["generation"], 1, 20, gs) || !strIn(data["profileId"], 1, 36, ps) ||
                !strIn(data["throughRevision"], 1, 20, rs) || !parseUnsigned(gs, 64, gen) || !parseUnsigned(rs, 64, rev))
            {
                fail("INVALID_MESSAGE");
                return;
            }
            if (!parseUnsigned(ps, 32, prof) || !prof)
            {
                fail("INVALID_PROFILE");
                return;
            }
            uint64_t through = 0;
            st = port->ackCloud(gen, (uint32_t)prof, rev, through);
            if (st == SyncStatus::OK)
            {
                d["generation"] = gs;
                d["profileId"] = ps;
                d["throughRevision"] = idString(through);
            }
        }
        if (st != SyncStatus::OK)
        {
            fail(syncStatusName(st));
            return;
        }
        if (measureJson(out) + 1 > TxFrameQueue::MAX_FRAME)
        {
            fail("INVALID_STATE");
            return;
        }
        reply(true, out);
        // The first completed sync starts the status stream, after the reply is out.
        if (op == SYNC_FINISH && !syncStarted_)
        {
            syncStarted_ = true;
            subStatus_ = true;
        }
        return;
    }
    case SUB:
    {
        uint8_t mask = 0;
        if (!parseGroups(data["groups"], mask))
        {
            fail("INVALID_MESSAGE");
            return;
        }
#ifdef ELXIE_SYNC_FIXTURE
        if (mask & G_SENSORS) {
            fail("INVALID_STATE");
            return;
        }
#endif
        if (autoStatus_ && (mask & G_STATUS))
        {
            fail("INVALID_STATE");
            return;
        }
        if (mask & G_STATUS)
            subStatus_ = true;
        if (mask & G_SENSORS)
            subSensors_ = true;
        const bool appOwns = api_->state().owner == Owner::APP;
        uint8_t granted = (mask & G_STATUS) ? G_STATUS : 0, pending = 0;
        if (mask & G_SENSORS)
            (appOwns ? granted : pending) |= G_SENSORS;
        JsonDocument out;
        JsonObject d = out["data"].to<JsonObject>();
        addGroups(d["granted"].to<JsonArray>(), granted);
        addGroups(d["pending"].to<JsonArray>(), pending);
        reply(true, out);
        return;
    }
    case UNSUB:
    {
        uint8_t mask = 0;
        if (!parseGroups(data["groups"], mask))
        {
            fail("INVALID_MESSAGE");
            return;
        }
#ifdef ELXIE_SYNC_FIXTURE
        if (mask & G_SENSORS) {
            fail("INVALID_STATE");
            return;
        }
#endif
        if (autoStatus_ && (mask & G_STATUS))
        {
            fail("INVALID_STATE");
            return;
        }
        if (mask & G_STATUS)
            subStatus_ = false;
        if (mask & G_SENSORS)
            subSensors_ = false;
        JsonDocument out;
        out["data"].to<JsonObject>();
        reply(true, out);
        return;
    }
    default:
        return;
    }
}

void Protocol::finishLink(LinkStatus s, const std::string &profileId, const std::string &cardId)
{
    JsonDocument out;
    out["v"] = 1;
    out["type"] = "res";
    out["id"] = linkReqId_;
    out["ok"] = s == LinkStatus::OK;
    if (s == LinkStatus::OK)
    {
        out["data"]["profileId"] = profileId;
        out["data"]["cardId"] = cardId;
    }
    else
    {
        JsonObject e = out["error"].to<JsonObject>();
        e["code"] = linkStatusName(s);
        e["retryable"] = false;
    }
    sink_->sendControl(dump(out));
    if (s == LinkStatus::OK)
    {
        // A first link can select the child; tell the app once the reply is out.
        const Companion now = api_->companion();
        if (now.available && (now.selectionRevision != linkCompanionBefore_.selectionRevision ||
                              now.activeProfileId != linkCompanionBefore_.activeProfileId))
            notifyProfileChanged(now);
    }
}

void Protocol::tick(uint32_t now)
{
    if (!api_ || !sink_ || !helloDone_)
        return;
    if (linkPending_)
    {
        LinkPort *port = api_->linkPort();
        std::string outProfile, outCard;
        const LinkStatus ls = port ? port->commit(linkLinkId_.c_str(), linkProfileId_.c_str(), linkName_.c_str(),
                                                  outProfile, outCard)
                                   : LinkStatus::INVALID_STATE;
        if (ls != LinkStatus::PENDING)
        {
            linkPending_ = false;
            finishLink(ls, outProfile, outCard);
        }
    }
    const State st = api_->state();

    if (subStatus_ && (!statusStarted_ || now - lastStatus_ >= STATUS_PERIOD_MS))
    {
        statusStarted_ = true;
        lastStatus_ = now;
        JsonDocument d;
        d["v"] = 1;
        d["type"] = "stream";
        d["name"] = "telemetry.status";
        JsonObject x = d["data"].to<JsonObject>();
        x["seq"] = statusSeq_++;
        x["uptimeMs"] = now;
        x["robotBatteryPct"] = st.robotBatteryPct;
        x["remoteConnected"] = st.remoteConnected;
        // A value and its age describe the same fresh report, or both are null.
        const bool freshRemote = st.remoteBatteryPct >= 0 && st.remoteBatteryPct <= 100 &&
                                 st.remoteBatteryAgeMs >= 0 && st.remoteBatteryAgeMs <= 10000;
        if (freshRemote)
            x["remoteBatteryPct"] = st.remoteBatteryPct;
        else
            x["remoteBatteryPct"] = nullptr;
        if (freshRemote)
            x["remoteBatteryAgeMs"] = st.remoteBatteryAgeMs;
        else
            x["remoteBatteryAgeMs"] = nullptr;
        sink_->sendStream(0, dump(d));
    }

    // The sensor group only runs while the app owns control, and starts at once when it does.
    const bool sensorsOn = subSensors_ && st.owner == Owner::APP;
    if (!sensorsOn)
    {
        sensorsWasOn_ = false;
        return;
    }
    if (!sensorsWasOn_ || now - lastSensors_ >= SENSORS_PERIOD_MS)
    {
        sensorsWasOn_ = true;
        lastSensors_ = now;
        const SensorSample s = api_->sensors();
        JsonDocument d;
        d["v"] = 1;
        d["type"] = "stream";
        d["name"] = "telemetry.sensors";
        JsonObject x = d["data"].to<JsonObject>();
        x["seq"] = sensorsSeq_++;
        x["uptimeMs"] = now;
        if (s.distanceMm >= 0)
            x["distanceMm"] = s.distanceMm;
        else
            x["distanceMm"] = nullptr;
        x["distanceValid"] = s.distanceMm >= 0;
        x["obstacleFrontLeft"] = s.obstacleFrontLeft;
        x["obstacleFrontRight"] = s.obstacleFrontRight;
        if (s.headingDeg >= 0)
            x["headingDeg"] = s.headingDeg;
        else
            x["headingDeg"] = nullptr;
        x["headingValid"] = s.headingDeg >= 0;
        x["suddenMotion"] = s.suddenMotion;
        x["motionValid"] = s.motionValid;
        x["touchActive"] = s.touchActive;
        x["sampleAgeMs"] = s.ageMs;
        sink_->sendStream(1, dump(d));
    }
}

void Protocol::notifyActivityChanged(Activity activity)
{
    if (!sink_ || !helloDone_)
        return;
    JsonDocument d;
    d["v"] = 1;
    d["type"] = "event";
    d["name"] = "device.stateChanged";
    d["data"]["activity"] = activityName(activity);
    sink_->sendControl(dump(d));
}

void Protocol::notifyMission(const mission::RuleMissionView &view)
{
    if (!sink_ || !appPlaysMissions())
        return;
    JsonDocument d;
    d["v"] = 1;
    d["type"] = "event";
    d["name"] = "mission.stateChanged";
    addMission(d["data"].to<JsonObject>(), view);
    sink_->sendControl(dump(d));
}

void Protocol::notifyProfileChanged(const Companion &c)
{
    if (!sink_ || !helloDone_ || !c.available)
        return;
    JsonDocument d;
    d["v"] = 1;
    d["type"] = "event";
    d["name"] = "profile.changed";
    JsonObject x = d["data"].to<JsonObject>();
    x["generation"] = idString(c.generation);
    x["selectionRevision"] = idString(c.selectionRevision);
    if (c.activeProfileId)
        x["activeProfileId"] = idString(c.activeProfileId);
    else
        x["activeProfileId"] = nullptr;
    sink_->sendControl(dump(d));
}

void Protocol::notifyOwnerChanged(Owner owner, OwnerReason reason, uint16_t sessionId)
{
    if (!sink_ || !helloDone_)
        return;
    JsonDocument d;
    d["v"] = 1;
    d["type"] = "event";
    d["name"] = "control.ownerChanged";
    JsonObject x = d["data"].to<JsonObject>();
    x["owner"] = ownerName(owner);
    x["reason"] = ownerReasonName(reason);
    if (owner == Owner::APP && sessionId != 0)
        x["sessionId"] = sessionString(sessionId);
    sink_->sendControl(dump(d));
}

void Protocol::notifyStopped(StopReason reason)
{
    if (!sink_ || !helloDone_)
        return;
    JsonDocument d;
    d["v"] = 1;
    d["type"] = "event";
    d["name"] = "control.stopped";
    d["data"]["reason"] = stopReasonName(reason);
    sink_->sendControl(dump(d));
}

} // namespace product
