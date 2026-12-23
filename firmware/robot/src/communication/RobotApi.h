#ifndef ROBOT_API_H
#define ROBOT_API_H

#include "ProductProtocol.h"
#include "FreeRideRules.h"
#include "BleManager.h"
#include "../core/RobotController.h"
#include "../core/ControllerManager.h"
#include "../hardware/SensorManager.h"
#include "../hardware/LedController.h"
#include "../hardware/BuzzerController.h"

// Sends the protocol's frames over BLE.
class BleFrameSink : public product::Sink
{
public:
    explicit BleFrameSink(BleManager &ble) : ble_(ble) {}
    void sendControl(const std::string &frame) override { ble_.sendTx(String(frame.c_str())); }
    void sendStream(uint8_t key, const std::string &frame) override { ble_.sendStream(key, String(frame.c_str())); }

private:
    BleManager &ble_;
};

// The robot behind the product protocol. The allow/deny rules are in FreeRideRules.h.
class RobotApi : public product::Api
{
public:
    void begin(RobotController &robot, ControllerManager &control, SensorManager &sensors, LedController &leds,
               BuzzerController &buzzer, product::Protocol &protocol);
    // Every loop, after the controllers have updated: pairing state for the activity, then the
    // robot-side changes (activity, owner, stops) reported to the app.
    void loop(bool pairingActive);
    void onAppDisconnected(); // forget what the app was told
    // Where the committed physical selection comes from (the profile store). Without it the
    // robot does not advertise profile.active.
    using CompanionSource = bool (*)(void *context, product::Companion &out);
    void setCompanionSource(CompanionSource source, void *context) { companionSource_ = source; companionContext_ = context; }
    // Call once after a card change is durably committed.
    void profileSelectionCommitted();
    void setLinkPort(product::LinkPort *port) { linkPort_ = port; }
    void setSyncPort(product::SyncPort *port) { syncPort_ = port; }

    const char *firmwareVersion() override;
    product::State state() override;
    product::Err startFreeRide(product::Activity &now) override;
    product::Err stopFreeRide(product::Activity &now) override;
    product::Err acquireControl(product::AcquireResult &out) override;
    product::Err releaseControl(uint16_t sessionId, product::Owner &owner, product::Activity &activity) override;
    void drive(uint16_t sessionId, uint16_t seq, int16_t x, int16_t y) override;
    void stop() override;
    product::Err honk(uint16_t durationMs) override;
    product::Err setMissionRule(uint8_t action) override;
    // mission.setRule works, but mission.rule is not advertised yet: the app's contract 0.3.0 refuses a
    // hello with a capability it does not know, so it could not connect at all. Return true once the
    // app has contract 0.4.0.
    bool missionRules() override { return false; }
    product::Err setLedColor(uint8_t r, uint8_t g, uint8_t b) override;
    product::SensorSample sensors() override;
    product::Companion companion() override;
    const char *deviceName() override;
    product::LinkPort *linkPort() override { return linkPort_; }
    product::SyncPort *syncPort() override { return syncPort_; }

private:
    product::Activity activity() const;
    product::Owner owner() const;
    product::Facts facts() const;

    RobotController *robot_ = nullptr;
    ControllerManager *control_ = nullptr;
    SensorManager *sensors_ = nullptr;
    LedController *leds_ = nullptr;
    BuzzerController *buzzer_ = nullptr;
    product::Protocol *protocol_ = nullptr;
    CompanionSource companionSource_ = nullptr;
    void *companionContext_ = nullptr;
    product::LinkPort *linkPort_ = nullptr;
    product::SyncPort *syncPort_ = nullptr;
    bool pairing_ = false;
    product::Activity lastActivity_ = product::Activity::IDLE;
    product::Owner lastOwner_ = product::Owner::NONE;
    product::OwnerReason reason_ = product::OwnerReason::RELEASED; // why the app lost control, if it did
    bool reasonSet_ = false;
};

#endif // ROBOT_API_H
