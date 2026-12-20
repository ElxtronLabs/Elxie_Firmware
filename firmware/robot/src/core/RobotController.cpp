#include "RobotController.h"
#include <math.h>
#include <string.h>
#include "LocalMenu.h"
#include "../communication/EspNowManager.h"
#include <Arduino.h>

static product::Owner toProductOwner(InputSource source)
{
    return source == InputSource::BLE ? product::Owner::APP
                                      : source == InputSource::ESP_NOW ? product::Owner::REMOTE : product::Owner::NONE;
}

static MotionOwner toMotionOwner(InputSource source)
{
    switch (source)
    {
    case InputSource::BLE:
        return MotionOwner::APP;
    case InputSource::ESP_NOW:
        return MotionOwner::REMOTE;
    default:
        return MotionOwner::NONE;
    }
}

void RobotController::begin(MotorController *motors, LedController *leds, DisplayController *display, BuzzerController *buzzer, LocalMenu *menu, GameManager *gameManager)
{
    pMotors = motors;
    motorSink.begin(motors);
    gate.begin(&motorSink, MOTION_SESSION_IDLE_MS);
    pLeds = leds;
    pDisplay = display;
    pBuzzer = buzzer;
    pLocalMenu = menu;
    pGameManager = gameManager;

    currentState.mode = TopLevelState::IDLE;
    currentState.activeOwner = InputSource::NONE;
    currentState.currentGame = GameId::NONE;
}

void RobotController::update(const SensorSnapshot &sensors, bool batteryLow)
{
    if (pMissions && !profileSwitching_)
        pMissions->service();

    // Free Ride lease: a held stick with no new input for a while counts as released, so the
    // robot can never keep driving on its own (lost radio packet, lost app "stop").
    const StopReason expired = gate.update(millis());
    if (expired == StopReason::LEASE_EXPIRED || expired == StopReason::SESSION_EXPIRED)
    {
        Serial.println(expired == StopReason::LEASE_EXPIRED ? "[RC] no input while the joystick was held: stopping"
                                                           : "[RC] app session idle: control goes back");
        stopEvent = expired;
        rcReqLeft = rcReqRight = 0;
        if (!rcBackoffUntil)
            rcWaitRelease = false;
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = 0;
        // A mission stays open: the wheels stop and the child must drive again.
    }

    // Head touch during Free Ride or a mission stops the robot (ARCHITECTURE: touch cancels movement).
    if (currentState.mode == TopLevelState::RC || currentState.mode == TopLevelState::GAME)
    {
        if (sensors.touchActive && !touchWas && (gate.requested() || gate.moving()))
        {
            Serial.println("[RC] head touch: stopping");
            stopMotion();
            stopEvent = StopReason::STOP; // a mission stays open; only the motion stops
        }
        touchWas = sensors.touchActive;
    }
    else
        touchWas = false;

    // State machine tick
    switch (currentState.mode)
    {
    case TopLevelState::IDLE:
        // Home screen (eyes / icon menu) is drawn by LocalMenu through the face engine.
        (void)batteryLow;
        break;
    case TopLevelState::RC:
        rcObstacleUpdate(sensors); // stop forward driving near an obstacle (ultrasonic only)
        break;
    case TopLevelState::GAME:
        if (pMissions && pMissions->active())
        {
            missionUpdate(sensors);
        }
        else if (pGameManager)
        {
            pGameManager->update(sensors);
        }
        break;
    case TopLevelState::BLOCKS:
        // The block engine (src/blocks) drives motors, OLED, LEDs and buzzer.
        break;
    }
}

void RobotController::stopAllMotion()
{
    gate.stop();
    currentState.leftMotorSpeed = 0;
    currentState.rightMotorSpeed = 0;
}

void RobotController::stopMission(const char* title, const char* detail)
{
    transitionToState(TopLevelState::IDLE);
    Serial.printf("[MISSION] %s: %s\n", title, detail);
    if (pLocalMenu)
        pLocalMenu->showMissionNotice(title, detail);
}

// A mission watches the child drive: it gets what the gate let through and the gyro, and tells
// us when to stop and when the remote may drive. Collision protection applies as in Free Ride.
void RobotController::missionUpdate(const SensorSnapshot &sensors)
{
    mission::Observation obs;
    obs.leftOut = gate.leftOut();
    obs.rightOut = gate.rightOut();
    float dps = 0;
    obs.yawValid = pMotors && pMotors->yawRate(dps);
    obs.yawRateDps = obs.yawValid ? (int16_t)lroundf(constrain(dps, -2000.0f, 2000.0f)) : 0;
    obs.touch = sensors.touchActive;
    obs.distanceCm = sensors.frontDistanceCm > 0
        ? static_cast<int16_t>(min(sensors.frontDistanceCm, 32767)) : -1;
    obs.bump = sensors.suddenMotion;

    const mission::StepResult r = pMissions->update(obs);
    if (r.stopMotion)
        stopMotion();
    else if (!r.manualDriveAllowed)
        stopAllMotion();
    if (r.manualDriveAllowed)
        rcObstacleUpdate(sensors, r.obstacleStopCm, r.obstacleClearCm); // mission may set a closer stop
    if (pMissions->finished())
        transitionToState(TopLevelState::IDLE); // back to the Games menu
}

void RobotController::stopMotion()
{
    stopAllMotion();
    rcReqLeft = rcReqRight = 0;
    if (!rcBackoffUntil)
        rcWaitRelease = false;
}

bool RobotController::appStartFreeRide()
{
    if (profileSwitching_) return false;
    if (currentState.mode == TopLevelState::RC)
        return true;
    if (currentState.mode != TopLevelState::IDLE)
        return false;
    transitionToState(TopLevelState::RC);
    rcStarter = product::Starter::APP;
    return true; // motors stay stopped; motion needs an owner and a drive frame
}

void RobotController::appDrive(uint16_t sessionId, uint16_t seq, int16_t x, int16_t y)
{
    if (profileSwitching_ || currentState.mode != TopLevelState::RC || gate.owner() != MotionOwner::APP)
        return;
    if (!gate.acceptAppFrame(sessionId, seq, millis()))
        return;
    int16_t left, right;
    mixDrive(x * 0.255f, y * 0.255f, left, right);
    rcRequest(InputSource::BLE, left, right);
}

void RobotController::mixDrive(float x, float y, int16_t &left, int16_t &right)
{
    // Turning gets gentler as speed goes up (full spin on the spot), and instead of
    // clipping at 255 both wheels are scaled together so the turn keeps its shape.
    const float speedFrac = min(fabsf(y), 200.0f) / 200.0f;
    const float k = 1.0f - (1.0f - RC_TURN_AT_SPEED) * speedFrac;
    float l = y + k * x;
    float r = y - k * x;
    const float m = max(fabsf(l), fabsf(r));
    if (m > 255.0f)
    {
        l *= 255.0f / m;
        r *= 255.0f / m;
    }
    l *= RC_SPEED_SCALE; // Free Ride top speed (remote and app)
    r *= RC_SPEED_SCALE;
    left = (int16_t)lroundf(l);
    right = (int16_t)lroundf(r);
}

void RobotController::onOwnershipChanged(InputSource previousOwner, InputSource newOwner)
{
    // A block program keeps running when the app or the remote comes or goes;
    // Blocks mode ends itself (src/blocks/blocks.cpp).
    if (currentState.mode == TopLevelState::BLOCKS)
    {
        gate.setOwner(toMotionOwner(newOwner), millis(), false); // the block engine drives the motors
        currentState.activeOwner = newOwner;
        return;
    }

    // Invalidate previous joystick state & stop motion immediately for safety
    stopMotion();

    if (pLeds)
        pLeds->clearStripBuffer();
    if (pBuzzer)
        pBuzzer->stop();
    if (pMissions && pMissions->active())
        stopMission("Mission stopped", newOwner == InputSource::NONE ? "Remote disconnected" : "Control changed");
    else if (pGameManager && currentState.mode == TopLevelState::GAME)
        pGameManager->abortGame();

    gate.setOwner(toMotionOwner(newOwner), millis());
    currentState.activeOwner = newOwner;

    // Connecting or disconnecting a link never starts or ends an activity by itself. Losing the
    // control of a Free Ride ends it, except that a Free Ride the app started outlives the remote.
    if (product::endsFreeRideOnOwnerChange(toProductOwner(previousOwner), toProductOwner(newOwner), rcStarter))
        transitionToState(TopLevelState::IDLE);
}

void RobotController::enterBlocks()
{
    if (profileSwitching_) return;
    if (pBuzzer)
        pBuzzer->stop();
    transitionToState(TopLevelState::BLOCKS); // aborts a running game
    stopAllMotion();
}

void RobotController::exitBlocks()
{
    if (currentState.mode != TopLevelState::BLOCKS)
        return;
    stopAllMotion();
    transitionToState(TopLevelState::IDLE);
}

void RobotController::beginProfileSwitch()
{
    profileSwitching_ = true;
    goIdle();
    stopEvent = StopReason::STOP;
}

void RobotController::finishProfileSwitch()
{
    stopAllMotion();
    gate.requireRemoteCentre();
    profileSwitching_ = false;
}

void RobotController::goIdle()
{
    stopAllMotion();
    if (pBuzzer)
        pBuzzer->stop();
    transitionToState(TopLevelState::IDLE);
}

void RobotController::transitionToState(TopLevelState newState)
{
    if (currentState.mode == newState)
        return;

    Serial.printf("[RobotController] State transition: %d -> %d\n", (int)currentState.mode, (int)newState);
    if (currentState.mode == TopLevelState::GAME)
    {
        if (pGameManager)
            pGameManager->abortGame();
        if (pMissions)
            pMissions->cancel(); // unfinished work is invalidated; a result being saved still resolves
        stopAllMotion();
    }

    if (currentState.mode == TopLevelState::RC)
        stopAllMotion(); // leaving Free Ride never leaves the wheels running
    currentState.mode = newState;
    rcStarter = product::Starter::NONE;
    rcReqLeft = rcReqRight = 0;
    rcCloseCount = 0;
    rcClearCount = 0;
    rcBackoffUntil = 0;
    rcWaitRelease = false;
    rcNeedRelease = false;
    gate.setForwardBlocked(false);
    if (rcBlocked)
    {
        rcBlocked = false;
        EspNowManager::getInstance().sendFeedback(0); // ALERT_OK
    }

    if (newState == TopLevelState::IDLE)
    {
        currentState.currentGame = GameId::NONE;
        stopAllMotion();
    }
}

void RobotController::handleCommand(const RobotCommand &cmd)
{
    if (profileSwitching_ && cmd.type != CommandType::STOP_MOTORS) return;
    switch (cmd.type)
    {
    case CommandType::STOP_MOTORS:
        stopAllMotion();
        if (currentState.mode == TopLevelState::RC)
        {
            // Stay in RC, just zero speed
        }
        break;

    case CommandType::DRIVE_DIRECT:
        if (currentState.mode == TopLevelState::RC && pMotors)
        {
            rcRequest(cmd.source, cmd.drive.leftSpeed, cmd.drive.rightSpeed);
        }
        break;

    case CommandType::SET_LED_COLOR:
        if (pLeds)
        {
            pLeds->setStripColor(cmd.led.r, cmd.led.g, cmd.led.b);
        }
        break;

    case CommandType::PLAY_BUZZER_TONE:
        if (pBuzzer)
        {
            pBuzzer->playTone(cmd.buzzer.frequency, cmd.buzzer.durationMs);
        }
        break;

    case CommandType::START_RC:
        if (currentState.activeOwner == cmd.source)
        {
            const bool wasRc = currentState.mode == TopLevelState::RC;
            transitionToState(TopLevelState::RC);
            if (!wasRc)
                rcStarter = cmd.source == InputSource::BLE ? product::Starter::APP : product::Starter::REMOTE;
        }
        break;

    case CommandType::EXIT_RC:
        // Only the client that started Free Ride can stop it (a Free Ride the app started is not
        // ended from the remote's menu).
        if (currentState.mode == TopLevelState::RC &&
            !(cmd.source == InputSource::ESP_NOW && rcStarter == product::Starter::APP))
        {
            stopAllMotion();
            transitionToState(TopLevelState::IDLE);
        }
        break;

    case CommandType::START_GAME:
        if (currentState.activeOwner == cmd.source)
        {
            transitionToState(TopLevelState::GAME);
            currentState.currentGame = cmd.game.gameId;
            if (pGameManager)
            {
                pGameManager->startGame(cmd.game.gameId, cmd.game.level, cmd.game.reqId);
            }
        }
        break;

    case CommandType::START_MISSION:
        // From the idle home screen, by the current owner (the remote's Games menu)
        if (cmd.source == InputSource::ESP_NOW && currentState.activeOwner == cmd.source &&
            currentState.mode == TopLevelState::IDLE && pMissions &&
            pMissions->start((mission::MissionId)cmd.mission.id))
        {
            transitionToState(TopLevelState::GAME);
            rcWaitRelease = true;
        }
        break;

    case CommandType::ABORT_GAME:
        if (currentState.mode == TopLevelState::GAME)
        {
            if (pGameManager)
            {
                pGameManager->abortGame();
            }
            stopAllMotion();
            if (pMissions && pMissions->active())
                stopMission("Mission ended", "Back button pressed");
            else
                transitionToState(TopLevelState::IDLE);
        }
        break;

    default:
        break;
    }
}

void RobotController::handleInputEvent(const InputEvent &event)
{
    if (profileSwitching_) return;
    // In Blocks mode the joystick and buttons belong to the block program.
    if (currentState.mode == TopLevelState::BLOCKS)
        return;

    if (currentState.mode == TopLevelState::GAME)
    {
        if (pMissions && pMissions->active())
        {
            // the remote drives while the mission allows it; the mission only watches
            if (pMissions->manualDriveAllowed() && event.source == InputSource::ESP_NOW &&
                event.type == InputEventType::JOYSTICK && pMotors)
            {
                int16_t left, right;
                mixDrive(event.data.joystick.x, event.data.joystick.y, left, right);
                rcRequest(event.source, left, right);
            }
        }
        else if (pGameManager)
        {
            pGameManager->handleInput(event);
        }
        return;
    }

    if (currentState.mode == TopLevelState::RC && pMotors)
    {
        if (event.type == InputEventType::JOYSTICK)
        {
            int16_t left, right;
            mixDrive(event.data.joystick.x, event.data.joystick.y, left, right);
            rcRequest(event.source, left, right);
        }
    }
    else if (event.type == InputEventType::ACTION_SELECT)
    {
        if (currentState.mode == TopLevelState::RC && pBuzzer)
        {
            // Horn: Play 1000Hz tone for 1000ms
            pBuzzer->playTone(1000, 1000);
        }
    }
    else if (event.type == InputEventType::BUTTON)
    {
        if (currentState.mode == TopLevelState::RC && pLeds)
        {
            if (event.data.button.buttonId == 1 && event.data.button.pressed)
            {
                static uint8_t colorState = 0;
                if (colorState == 0)
                    pLeds->setStripColor(255, 0, 0); // Red
                else if (colorState == 1)
                    pLeds->setStripColor(0, 255, 0); // Green
                else if (colorState == 2)
                    pLeds->setStripColor(0, 0, 255); // Blue
                else
                    pLeds->setStripColor(0, 0, 0); // Off

                colorState = (colorState + 1) % 4;
            }
        }
    }
}

// ------------------------------------------------------------------ Free Ride collision stop
// Front ultrasonic sensor only. When blocked, the forward part of the drive is removed:
// reversing and turning on the spot still work, so a child can always back off or turn away.
void RobotController::rcRequest(InputSource source, int16_t left, int16_t right)
{
    rcReqLeft = left;
    rcReqRight = right;
    if (rcBackoffUntil)
        return; // during the automatic back-off the joystick is ignored
    if (rcWaitRelease)
    { // after the back-off the robot stands still until the child lets go of the stick
        if (left != 0 || right != 0)
            return;
        rcWaitRelease = false;
    }
    // A held stick must keep arriving: the remote sends ~50 times a second, the app every 50-100 ms.
    const uint32_t leaseMs = source == InputSource::ESP_NOW ? INPUT_TIMEOUT_REMOTE_MS : MOTION_APP_LEASE_MS;
    const MotionSource who = source == InputSource::BLE ? MotionSource::APP : MotionSource::REMOTE;
    if (!gate.drive(who, left, right, millis(), leaseMs))
        return;
    currentState.leftMotorSpeed = gate.leftOut();
    currentState.rightMotorSpeed = gate.rightOut();
}

// stopCm / clearCm: 0 = the Free Ride values. A mission may ask for a closer stop (e.g. parking);
// Only Free Ride backs off by itself; a mission just loses forward driving. The gate still removes forward driving: nothing bypasses it.
void RobotController::rcObstacleUpdate(const SensorSnapshot &sensors, uint8_t stopCm, uint8_t clearCm)
{
    const int stopAt = stopCm ? stopCm : RC_OBSTACLE_STOP_CM;
    const int clearAt = stopCm ? (clearCm > stopCm ? clearCm : stopCm + 1) : RC_OBSTACLE_CLEAR_CM;
    const bool backoff = currentState.mode == TopLevelState::RC && RC_OBSTACLE_BACKOFF_MS > 0;
    if (rcBackoffUntil && (long)(millis() - rcBackoffUntil) >= 0)
    { // back-off done: stop and wait for the stick to be let go (then forward is still blocked)
        rcBackoffUntil = 0;
        rcWaitRelease = rcReqLeft != 0 || rcReqRight != 0;
        gate.drive(MotionSource::SAFETY, 0, 0, millis(), 0);
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = 0;
    }

    const int d = sensors.frontDistanceCm; // -1 = no echo = nothing in range (clear)
    const bool close = d > 0 && d <= stopAt;
    const bool clear = d <= 0 || d > clearAt;
    rcCloseCount = close ? (uint8_t)min(rcCloseCount + 1, 255) : 0;
    rcClearCount = clear ? (uint8_t)min(rcClearCount + 1, 255) : 0;

    // The HC-SR04 often misses single echoes (-1), so a stop is only lifted after several
    // clear readings in a row; a reading between STOP and CLEAR keeps it as it is.
    // After a stop the child must also let go of forward once, so holding the stick does
    // not make the robot bounce (back off, drive in, back off...).
    if (rcNeedRelease && (rcReqLeft + rcReqRight) / 2 <= 0)
        rcNeedRelease = false;
    bool blocked = rcBlocked;
    if (!rcBlocked && rcCloseCount >= 2)
        blocked = true;
    else if (rcBlocked && rcClearCount >= RC_OBSTACLE_CLEAR_READINGS && !rcNeedRelease)
        blocked = false;
    if (blocked == rcBlocked)
        return;

    rcBlocked = blocked;
    gate.setForwardBlocked(blocked); // removes / restores the forward part of the standing request
    if (blocked)
        rcNeedRelease = true;
    Serial.printf("[RC] obstacle %s (%d cm)\n", !blocked ? "cleared" : backoff ? "ahead: backing off, forward stopped" : "ahead: forward stopped", d);
    EspNowManager::getInstance().sendFeedback(blocked ? 1 : 0); // remote: short buzz on 1
    if (blocked && pMotors && backoff)
    { // new obstacle: back up a little by itself, once
        gate.drive(MotionSource::SAFETY, -RC_OBSTACLE_BACKOFF_SPEED, -RC_OBSTACLE_BACKOFF_SPEED, millis(), 0);
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = -RC_OBSTACLE_BACKOFF_SPEED;
        rcBackoffUntil = millis() + RC_OBSTACLE_BACKOFF_MS;
        if (rcBackoffUntil == 0)
            rcBackoffUntil = 1;
    }
}

bool RobotController::motorSerialCommand(const char *line)
{
    if (strcmp(line, "rcdebug") && strcmp(line, "yawtest") && strcmp(line, "drivetest") &&
        strncmp(line, "dirtest", 7))
        return false;
    if (!pMotors)
        return true;
    if (profileSwitching_ || currentState.mode == TopLevelState::BLOCKS || currentState.mode == TopLevelState::GAME)
    {
        Serial.println("Leave Blocks / the game first (robot on the home screen), then try again");
        return true;
    }
    if (strcmp(line, "rcdebug"))
        stopAllMotion();
    return pMotors->serialCommand(line);
}
