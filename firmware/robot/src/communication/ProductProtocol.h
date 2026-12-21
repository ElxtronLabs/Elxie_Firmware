#ifndef PRODUCT_PROTOCOL_H
#define PRODUCT_PROTOCOL_H

#include <stdint.h>
#include <string>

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
    virtual SensorSample sensors() = 0;
    virtual Companion companion() { return {}; }
    virtual const char *deviceName() { return "ELXIE"; }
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
    static constexpr uint8_t VERSION_MINOR = 0;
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

    bool handshakeDone() const { return helloDone_; }

private:
#ifdef ELXIE_SYNC_FIXTURE
    fixture::FixtureSync* fixture_ = nullptr;
#endif
    Api *api_ = nullptr;
    Sink *sink_ = nullptr;
    bool helloDone_ = false;
    bool subStatus_ = false, subSensors_ = false;
    bool statusStarted_ = false, sensorsStarted_ = false, sensorsWasOn_ = false;
    uint32_t lastStatus_ = 0, lastSensors_ = 0;
    uint16_t statusSeq_ = 0, sensorsSeq_ = 0;
};

} // namespace product

#endif // PRODUCT_PROTOCOL_H
