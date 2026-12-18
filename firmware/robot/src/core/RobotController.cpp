#include "RobotController.h"
#include "../communication/BleProtocol.h"
#include <math.h>
#include <string.h>
#include "LocalMenu.h"
#include "../communication/EspNowManager.h"
#include <Arduino.h>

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
    gate.begin(&motorSink, 0); // no app session timeout until the product protocol lands (P2.4)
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
    // Free Ride lease: a held stick with no new input for a while counts as released, so the
    // robot can never keep driving on its own (lost radio packet, lost app "stop").
    if (gate.update(millis()) == StopReason::LEASE_EXPIRED)
    {
        Serial.println("[RC] no input while the joystick was held: stopping");
        rcReqLeft = rcReqRight = 0;
        if (!rcBackoffUntil)
            rcWaitRelease = false;
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = 0;
    }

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
        if (pGameManager)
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

void RobotController::onOwnershipChanged(InputSource previousOwner, InputSource newOwner)
{
    // A block program keeps running when the app or the remote comes or goes;
    // Blocks mode ends itself (src/blocks/blocks.cpp).
    if (currentState.mode == TopLevelState::BLOCKS)
    {
        gate.setOwner(toMotionOwner(newOwner), millis(), false); // the block engine drives the motors
        currentState.activeOwner = newOwner;
        if (newOwner == InputSource::BLE && pLocalMenu)
            pLocalMenu->reset();
        return;
    }

    // 1. Invalidate previous joystick state & stop motion immediately for safety
    stopAllMotion();

    if (pLeds)
        pLeds->clearStripBuffer();
    if (pBuzzer)
        pBuzzer->stop();
    if (pGameManager && currentState.mode == TopLevelState::GAME)
        pGameManager->abortGame();

    gate.setOwner(toMotionOwner(newOwner), millis());
    currentState.activeOwner = newOwner;

    // If BLE connects at any point, reset/exit local OLED menu
    if (newOwner == InputSource::BLE && pLocalMenu)
    {
        pLocalMenu->reset();
    }

    // 2. Establish top-level mode based on new owner
    if (newOwner == InputSource::NONE)
    {
        transitionToState(TopLevelState::IDLE);
    }
    else if (newOwner == InputSource::BLE)
    {
        // BLE connection does NOT automatically start RC or GAME; stays ready until explicitly commanded
        transitionToState(TopLevelState::IDLE);
    }
    else if (newOwner == InputSource::ESP_NOW)
    {
        // ESP-NOW connection goes to IDLE so the menu takes over
        transitionToState(TopLevelState::IDLE);
    }
}

void RobotController::enterBlocks()
{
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
    if (currentState.mode == TopLevelState::GAME && pGameManager)
    {
        pGameManager->abortGame();
    }

    if (currentState.mode == TopLevelState::RC)
        stopAllMotion(); // leaving Free Ride never leaves the wheels running
    currentState.mode = newState;
    rcReqLeft = rcReqRight = 0;
    rcCloseCount = 0;
    rcClearCount = 0;
    rcBackoffUntil = 0;
    rcWaitRelease = false;
    rcNeedRelease = false;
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
            transitionToState(TopLevelState::RC);
        }
        break;

    case CommandType::EXIT_RC:
        if (currentState.mode == TopLevelState::RC)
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

    case CommandType::ABORT_GAME:
        if (currentState.mode == TopLevelState::GAME)
        {
            if (pGameManager)
            {
                pGameManager->abortGame();
            }
            stopAllMotion();
            transitionToState(TopLevelState::IDLE);
        }
        break;

    default:
        break;
    }
}

void RobotController::handleInputEvent(const InputEvent &event)
{
    // In Blocks mode the joystick and buttons belong to the block program.
    if (currentState.mode == TopLevelState::BLOCKS)
        return;

    if (currentState.mode == TopLevelState::GAME && pGameManager)
    {
        pGameManager->handleInput(event);
        return;
    }

    if (event.source == InputSource::BLE && currentState.mode == TopLevelState::IDLE)
    {
        transitionToState(TopLevelState::RC);
    }

    if (currentState.mode == TopLevelState::RC && pMotors)
    {
        if (event.type == InputEventType::JOYSTICK)
        {
            // Turning gets gentler as speed goes up (full spin on the spot), and instead of
            // clipping at 255 both wheels are scaled together so the turn keeps its shape.
            const float y = event.data.joystick.y;
            const float x = event.data.joystick.x;
            const float speedFrac = min(fabsf(y), 200.0f) / 200.0f;
            const float k = 1.0f - (1.0f - RC_TURN_AT_SPEED) * speedFrac;
            float left = y + k * x;
            float right = y - k * x;
            const float m = max(fabsf(left), fabsf(right));
            if (m > 255.0f)
            {
                left *= 255.0f / m;
                right *= 255.0f / m;
            }
            left *= RC_SPEED_SCALE; // Free Ride top speed (remote and app)
            right *= RC_SPEED_SCALE;
            rcRequest(event.source, (int16_t)lroundf(left), (int16_t)lroundf(right));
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
    // A held stick must keep arriving: the remote sends ~50 times a second, a new app every
    // 150 ms ("ka" flag). An older app that does not repeat input has no expiry.
    uint32_t leaseMs = 0;
    if (source == InputSource::ESP_NOW)
        leaseMs = INPUT_TIMEOUT_REMOTE_MS;
    else if (source == InputSource::BLE && BleProtocol::appRepeatsInput())
        leaseMs = INPUT_TIMEOUT_APP_MS;
    const MotionSource who = source == InputSource::BLE ? MotionSource::APP : MotionSource::REMOTE;
    if (!gate.drive(who, left, right, millis(), leaseMs))
        return;
    currentState.leftMotorSpeed = gate.leftOut();
    currentState.rightMotorSpeed = gate.rightOut();
}

void RobotController::rcObstacleUpdate(const SensorSnapshot &sensors)
{
    if (rcBackoffUntil && (long)(millis() - rcBackoffUntil) >= 0)
    { // back-off done: stop and wait for the stick to be let go (then forward is still blocked)
        rcBackoffUntil = 0;
        rcWaitRelease = rcReqLeft != 0 || rcReqRight != 0;
        gate.drive(MotionSource::SAFETY, 0, 0, millis(), 0);
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = 0;
    }

    const int d = sensors.frontDistanceCm; // -1 = no echo = nothing in range (clear)
    const bool close = d > 0 && d <= RC_OBSTACLE_STOP_CM;
    const bool clear = d <= 0 || d > RC_OBSTACLE_CLEAR_CM;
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
    Serial.printf("[RC] obstacle %s (%d cm)\n", blocked ? "ahead: backing off, forward stopped" : "cleared", d);
    EspNowManager::getInstance().sendFeedback(blocked ? 1 : 0); // remote: short buzz on 1
    if (blocked && pMotors && RC_OBSTACLE_BACKOFF_MS > 0)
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
    if (currentState.mode == TopLevelState::BLOCKS || currentState.mode == TopLevelState::GAME)
    {
        Serial.println("Leave Blocks / the game first (robot on the home screen), then try again");
        return true;
    }
    if (strcmp(line, "rcdebug"))
        stopAllMotion();
    return pMotors->serialCommand(line);
}
