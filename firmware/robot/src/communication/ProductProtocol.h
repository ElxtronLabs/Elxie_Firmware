#ifndef PRODUCT_PROTOCOL_H
#define PRODUCT_PROTOCOL_H

#include <stdint.h>
#include <string>

#include "../games/missions/RuleMissionView.h"

// Product BLE protocol engine: parses and validates frames against contracts/product/messages.json,
// answers them through Api, and emits events and telemetry streams through Sink.
// No Arduino or BLE here, so it is tested on the host with the contract fixtures.
// Not connected to the robot yet: P2.4 supplies the real Api and replaces the legacy handlers.

#ifdef ELXIE_SYNC_FIXTURE
namespace fixture { class FixtureSync; }
#endif

namespace product
{

enum class Activity : uint8_t { IDLE, FREE_RIDE, GAME, BLOCKS, PAIRING };
enum class Owner : uint8_t { NONE, REMOTE, APP };
enum class Err : uint8_t { OK, INVALID_STATE, BUSY, CONTROL_DENIED, SAFETY_RESTRICTED, SESSION_EXPIRED };
enum class OwnerReason : uint8_t { ACQUIRED, RELEASED, DISCONNECTED, SESSION_EXPIRED, REMOTE_LINK };
enum class StopReason : uint8_t { STOP, LEASE_EXPIRED, RELEASED, DISCONNECTED, SESSION_EXPIRED };

struct State
{
    Activity activity = Activity::IDLE;
    Owner owner = Owner::NONE;
    bool remoteConnected = false;
    uint8_t robotBatteryPct = 0;
    int16_t remoteBatteryPct = -1; // -1: unknown / remote absent
    int32_t remoteBatteryAgeMs = -1; // age of that report; -1 with no report
};

struct AcquireResult
{
    uint16_t sessionId = 0;
    uint16_t leaseMs = 0;
    uint32_t sessionIdleMs = 0;
    Owner previousOwner = Owner::NONE;
};

struct SensorSample
{
    int16_t distanceMm = -1; // -1: no echo
    bool obstacleFrontLeft = false;
    bool obstacleFrontRight = false;
    int16_t headingDeg = -1; // -1: no magnetometer
    bool suddenMotion = false;
    bool touchActive = false;
    bool motionValid = true;   // false: no motion sensor, suddenMotion means nothing
    uint32_t ageMs = 0;        // how old the readings are when they are sent
};

// Identity and physical profile selection for the companion app. Not available (the default)
// until the profile store has restored a valid state. Ids are numeric on the robot and decimal
// strings on the wire. activeProfileId 0 = no child selected.
struct Companion
{
    bool available = false;
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint64_t selectionRevision = 0;
    uint32_t activeProfileId = 0;
    int16_t petScore = -1; // no score when no child is selected
};

// Child profile linking (profile.beginLink / profile.link). Implemented by the profile layer.
// Session and ownership authorization is not part of this port yet.
enum class LinkStatus : uint8_t
{
    OK, PENDING, INVALID_STATE, BUSY, CARD_NOT_PRESENT, CARD_CHANGED, CARD_IN_USE,
    LINK_EXPIRED, PROFILE_LIMIT, INVALID_PROFILE, STORAGE_FAILURE
};

class LinkPort
{
public:
    virtual ~LinkPort() = default;
    // True only while profile storage and card reading can complete a link.
    virtual bool ready() = 0;
    // The same pending link comes back on retry for the same card on the same connection.
    virtual LinkStatus begin(std::string &linkId, std::string &cardId) = 0;
    // PENDING: the save is running. Call again with the same arguments until it settles.
    // name is 1-14 characters of UTF-8, validated by the protocol.
    virtual LinkStatus commit(const char *linkId, const char *profileId, const char *name,
                              std::string &outProfileId, std::string &outCardId) = 0;
    virtual void connectionClosed() = 0;
};

// Mission progress sync (sync.begin / sync.page / sync.finish / sync.ackCloud). Implemented by the
// profile layer. Session and ownership authorization is not part of this port yet. Ids are numeric
// on the robot and decimal strings on the wire.
enum class SyncStatus : uint8_t
{
    OK, INVALID_MESSAGE, INVALID_STATE, INVALID_PROFILE, BUSY, STORAGE_FAILURE, TRANSFER_EXPIRED
};

struct SyncCursorIn
{
    uint32_t profileId = 0;
    uint64_t revision = 0;
};

struct SyncProfileInfo
{
    uint32_t profileId = 0;
    bool snapshot = false;
    uint16_t recordCount = 0;
    uint8_t unlockedAdventures[4] = {};
    uint8_t unlockedCount = 0;
};

struct SyncManifest
{
    uint32_t syncId = 0;
    uint64_t generation = 0;
    uint64_t throughRevision = 0;
    uint8_t profileCount = 0;
    SyncProfileInfo profiles[2];
};

struct SyncRecord
{
    char missionId[8] = {}; // "1.1" .. "4.7"
    uint64_t revision = 0;
    uint8_t bestStars = 0;
    bool completion = false, anotherApproach = false, bonus = false;
};

class SyncPort
{
public:
    virtual ~SyncPort() = default;
    // True only while the profile store can serve a sync.
    virtual bool ready() = 0;
    // generation: absent for a first sync, then no cursors are allowed.
    virtual SyncStatus begin(bool hasGeneration, uint64_t generation, const SyncCursorIn *cursors, uint8_t cursorCount,
                             SyncManifest &out) = 0;
    virtual SyncStatus page(uint32_t syncId, uint32_t profileId, uint32_t index, SyncRecord &out) = 0;
    // First successful finish on a transfer. Repeating it on the same transfer succeeds again.
    virtual SyncStatus finish(uint32_t syncId) = 0;
    // outThrough: the child's recorded cloud watermark after this call.
    virtual SyncStatus ackCloud(uint64_t generation, uint32_t profileId, uint64_t throughRevision, uint64_t &outThrough) = 0;
    virtual void connectionClosed() = 0;
};

// What the robot provides. Every call is made from the main loop.
class Api
{
public:
    virtual ~Api() = default;
    virtual const char *firmwareVersion() = 0;
    virtual State state() = 0;
    virtual Err startFreeRide(Activity &now) = 0;
    virtual Err stopFreeRide(Activity &now) = 0;
    virtual Err acquireControl(AcquireResult &out) = 0;
    virtual Err releaseControl(uint16_t sessionId, Owner &owner, Activity &activity) = 0;
    virtual void drive(uint16_t sessionId, uint16_t seq, int16_t x, int16_t y) = 0; // -1000..1000
    virtual void stop() = 0;
    virtual Err honk(uint16_t durationMs) = 0;
    virtual Err setLedColor(uint8_t r, uint8_t g, uint8_t b) = 0;
    // Missions 3.3-3.5 played from the app (contracts/product/MISSION_RULES.md).
    virtual bool missionRules() { return false; } // the robot plays them: advertise mission.rule
    virtual bool ruleMission(mission::RuleMissionView &out) { (void)out; return false; } // false: none open
    virtual Err joinMission(uint32_t attempt) { (void)attempt; return Err::INVALID_STATE; }
    virtual Err setMissionRule(uint32_t attempt, mission::RuleAction action) { (void)attempt; (void)action; return Err::INVALID_STATE; }
    virtual Err missionInput(uint32_t attempt, mission::RuleInput input) { (void)attempt; (void)input; return Err::INVALID_STATE; }
    virtual SensorSample sensors() = 0;
    virtual Companion companion() { return {}; }
    virtual const char *deviceName() { return "ELXIE"; }
    virtual LinkPort *linkPort() { return nullptr; }
    virtual SyncPort *syncPort() { return nullptr; }
};

// Where frames go. sendStream keeps only the latest frame per key (0 status, 1 sensors).
class Sink
{
public:
    virtual ~Sink() = default;
    virtual void sendControl(const std::string &frame) = 0;
    virtual void sendStream(uint8_t key, const std::string &frame) = 0;
};

class Protocol
{
public:
    static constexpr uint8_t VERSION_MAJOR = 1;
    static constexpr uint8_t VERSION_MINOR = 2;
    static constexpr uint8_t MISSION_MINOR = 2; // apps from here on play missions 3.3-3.5
    static constexpr uint32_t STATUS_PERIOD_MS = 1000;  // target rates, not validated
    static constexpr uint32_t SENSORS_PERIOD_MS = 200;

    void begin(Api *api, Sink *sink);
#ifdef ELXIE_SYNC_FIXTURE
    void attachFixture(fixture::FixtureSync* sync) { fixture_ = sync; }
#endif
    void onDisconnect(); // forget the handshake and the subscriptions
    void onFrame(const char *text, uint32_t now);
    void tick(uint32_t now); // telemetry; call every loop pass

    // Robot-side changes, reported to the app once it has said hello.
    void notifyActivityChanged(Activity activity);
    void notifyOwnerChanged(Owner owner, OwnerReason reason, uint16_t sessionId);
    void notifyStopped(StopReason reason);
    // After the selection is durably committed. Sent only once the app has said hello.
    void notifyProfileChanged(const Companion &companion);

    void notifyMission(const mission::RuleMissionView &view);

    bool handshakeDone() const { return helloDone_; }
    bool appPlaysMissions() const { return helloDone_ && clientMinor_ >= MISSION_MINOR; }

private:
#ifdef ELXIE_SYNC_FIXTURE
    fixture::FixtureSync* fixture_ = nullptr;
#endif
    Api *api_ = nullptr;
    Sink *sink_ = nullptr;
    bool helloDone_ = false;
    uint8_t clientMinor_ = 0;
    bool autoStatus_ = false; // this connection advertised sync.progress and telemetry.status
    // One profile.link save can be running at a time; its reply goes out when the save settles.
    bool linkPending_ = false;
    bool syncStarted_ = false; // status stream already started by a successful sync.finish
    std::string linkReqId_, linkLinkId_, linkProfileId_, linkName_;
    Companion linkCompanionBefore_;
    void finishLink(LinkStatus s, const std::string &profileId, const std::string &cardId);
    bool subStatus_ = false, subSensors_ = false;
    bool statusStarted_ = false, sensorsStarted_ = false, sensorsWasOn_ = false;
    uint32_t lastStatus_ = 0, lastSensors_ = 0;
    uint16_t statusSeq_ = 0, sensorsSeq_ = 0;
};

} // namespace product

#endif // PRODUCT_PROTOCOL_H
