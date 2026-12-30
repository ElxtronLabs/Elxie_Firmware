#include "RobotApi.h"

#include "EspNowManager.h"
#include "../blocks/blocks.h"
#include "../config/BoardConfig.h"
#include "../hardware/BatteryLevel.h"

using namespace product;

void RobotApi::begin(RobotController &robot, ControllerManager &control, SensorManager &sensors, LedController &leds,
                     BuzzerController &buzzer, Protocol &protocol)
{
    robot_ = &robot;
    control_ = &control;
    sensors_ = &sensors;
    leds_ = &leds;
    buzzer_ = &buzzer;
    protocol_ = &protocol;
    onAppDisconnected();
}

void RobotApi::onAppDisconnected()
{
    lastActivity_ = activity();
    lastOwner_ = owner();
    reasonSet_ = false;
    blocks::setMissionAppLink(false); // a mission the app played: ELXIE stops, the remote goes on
}

Activity RobotApi::activity() const
{
    if (pairing_)
        return Activity::PAIRING;
    switch (robot_->getState().mode)
    {
    case TopLevelState::RC: return Activity::FREE_RIDE;
    case TopLevelState::GAME: return Activity::GAME;
    case TopLevelState::BLOCKS: return Activity::BLOCKS;
    default: return Activity::IDLE;
    }
}

Owner RobotApi::owner() const
{
    switch (control_->getActiveOwner())
    {
    case InputSource::BLE: return Owner::APP;
    case InputSource::ESP_NOW: return Owner::REMOTE;
    default: return Owner::NONE;
    }
}

Facts RobotApi::facts() const
{
    Facts f;
    f.activity = activity();
    f.owner = owner();
    f.starter = robot_->freeRideStarter();
    return f;
}

void RobotApi::loop(bool pairingActive)
{
    pairing_ = pairingActive;

    // App control only exists inside Free Ride: starting Blocks, pairing or going idle ends it.
    if (control_->appHoldsControl() && robot_->getState().mode != TopLevelState::RC)
    {
        reason_ = OwnerReason::RELEASED;
        reasonSet_ = true;
        control_->revokeApp();
    }
    // The app stopped sending anything for the session idle time: control goes back to the remote.
    const ::StopReason stopped = robot_->takeStopEvent();
    if (stopped == ::StopReason::SESSION_EXPIRED)
    {
        reason_ = OwnerReason::SESSION_EXPIRED;
        reasonSet_ = true;
        control_->revokeApp();
    }
    if (control_->takeAppLinkLost())
    {
        reason_ = OwnerReason::DISCONNECTED;
        reasonSet_ = true;
    }

    if (stopped == ::StopReason::LEASE_EXPIRED)
        protocol_->notifyStopped(product::StopReason::LEASE_EXPIRED);
    else if (stopped == ::StopReason::SESSION_EXPIRED)
        protocol_->notifyStopped(product::StopReason::SESSION_EXPIRED);
    else if (stopped == ::StopReason::STOP)
        protocol_->notifyStopped(product::StopReason::STOP);

    const Owner now = owner();
    if (now != lastOwner_)
    {
        OwnerReason why = OwnerReason::REMOTE_LINK;
        if (now == Owner::APP)
            why = OwnerReason::ACQUIRED;
        else if (lastOwner_ == Owner::APP)
            why = reasonSet_ ? reason_ : OwnerReason::RELEASED;
        lastOwner_ = now;
        reasonSet_ = false;
        protocol_->notifyOwnerChanged(now, why, now == Owner::APP ? robot_->appSessionId() : 0);
    }
    const Activity act = activity();
    if (act != lastActivity_)
    {
        lastActivity_ = act;
        protocol_->notifyActivityChanged(act);
    }
    blocks::setMissionAppLink(protocol_->appPlaysMissions());
    mission::RuleMissionView view;
    if (blocks::takeMissionState(view)) // taken also without an app, which reads the state after its hello
        protocol_->notifyMission(view);
}

Companion RobotApi::companion()
{
    Companion c;
    if (companionSource_ && companionSource_(companionContext_, c) && c.robotId && c.generation)
        c.available = true;
    else
        c = Companion{};
    return c;
}

const char *RobotApi::deviceName() { return DEVICE_NAME; }

void RobotApi::profileSelectionCommitted() { protocol_->notifyProfileChanged(companion()); }

const char *RobotApi::firmwareVersion() { return FIRMWARE_VERSION; }

State RobotApi::state()
{
    State s;
    s.activity = activity();
    s.owner = owner();
    s.remoteConnected = EspNowManager::getInstance().isConnected();
    s.robotBatteryPct = battery::percent();
    uint8_t pct = 0;
    uint16_t mv = 0;
    const bool haveRemote = EspNowManager::getInstance().remoteBattery(pct, mv);
    s.remoteBatteryPct = haveRemote ? (int16_t)pct : (int16_t)-1;
    s.remoteBatteryAgeMs = haveRemote ? (int32_t)EspNowManager::getInstance().remoteBatteryAgeMs() : -1;
    return s;
}

Err RobotApi::startFreeRide(Activity &now)
{
    const Err e = checkStartFreeRide(facts());
    if (e == Err::OK && !robot_->appStartFreeRide())
        return Err::BUSY;
    now = activity();
    return e;
}

Err RobotApi::stopFreeRide(Activity &now)
{
    const Facts f = facts();
    const Err e = checkStopFreeRide(f);
    if (e == Err::OK && f.activity == Activity::FREE_RIDE)
        robot_->goIdle();
    now = activity();
    return e;
}

Err RobotApi::acquireControl(AcquireResult &out)
{
    if (robot_->profileSwitching()) return Err::BUSY;
    const Facts f = facts();
    const Err e = checkAcquire(f);
    if (e != Err::OK)
        return e;
    out.previousOwner = f.owner;
    if (f.owner != Owner::APP)
    {
        control_->grantApp(); // stops motion, remote goes inactive, new session
        if (!control_->appHoldsControl())
            return Err::INVALID_STATE; // the link dropped meanwhile
    }
    out.sessionId = robot_->appSessionId();
    out.leaseMs = MOTION_APP_LEASE_MS;
    out.sessionIdleMs = MOTION_SESSION_IDLE_MS;
    return Err::OK;
}

Err RobotApi::releaseControl(uint16_t sessionId, Owner &ownerOut, Activity &activityOut)
{
    const Err e = checkRelease(facts(), sessionId != 0 && sessionId == robot_->appSessionId());
    if (e != Err::OK)
        return e;
    reason_ = OwnerReason::RELEASED;
    reasonSet_ = true;
    control_->revokeApp(); // motors stop, back to idle, the remote must show a centred stick first
    robot_->goIdle();
    ownerOut = owner();
    activityOut = activity();
    return Err::OK;
}

void RobotApi::drive(uint16_t sessionId, uint16_t seq, int16_t x, int16_t y) { robot_->appDrive(sessionId, seq, x, y); }

void RobotApi::stop() { robot_->stopMotion(); }

Err RobotApi::honk(uint16_t durationMs)
{
    const Err e = checkFeedback(facts());
    if (e == Err::OK)
        buzzer_->playTone(1000, durationMs);
    return e;
}

Err RobotApi::setLedColor(uint8_t r, uint8_t g, uint8_t b)
{
    const Err e = checkFeedback(facts());
    if (e == Err::OK)
        leds_->setStripColor(r, g, b);
    return e;
}

// Adventure 3 runs in Blocks mode (Bat Ears): the app's buttons go there.
bool RobotApi::ruleMission(mission::RuleMissionView &out) { return blocks::missionState(out); }
Err RobotApi::joinMission(uint32_t attempt) { return blocks::missionJoin(attempt) ? Err::OK : Err::INVALID_STATE; }
Err RobotApi::setMissionRule(uint32_t attempt, mission::RuleAction action)
{
    return blocks::missionRule(attempt, (uint8_t)action) ? Err::OK : Err::INVALID_STATE;
}
Err RobotApi::missionInput(uint32_t attempt, mission::RuleInput input)
{
    return blocks::missionInput(attempt, input) ? Err::OK : Err::INVALID_STATE;
}

SensorSample RobotApi::sensors()
{
    const SensorSnapshot s = sensors_->getSnapshot();
    SensorSample out;
    out.distanceMm = s.frontDistanceCm > 0 ? (int16_t)(s.frontDistanceCm * 10) : (int16_t)-1;
    out.obstacleFrontLeft = s.obstacleFrontLeft;
    out.obstacleFrontRight = s.obstacleFrontRight;
    out.headingDeg = sensors_->isQmc5883Present() ? (int16_t)((uint32_t)s.heading * 360u / 256u) : (int16_t)-1;
    out.suddenMotion = s.suddenMotion;
    out.touchActive = s.touchActive;
    out.motionValid = sensors_->isMpu6050Present();
    out.ageMs = millis() - s.timestamp; // the snapshot is only refreshed while the robot is not in Blocks mode
    return out;
}
