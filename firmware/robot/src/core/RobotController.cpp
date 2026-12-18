#include "RobotController.h"
#include <math.h>
#include <string.h>
#include "LocalMenu.h"
#include "../communication/EspNowManager.h"
#include <Arduino.h>

void RobotController::begin(MotorController *motors, LedController *leds, DisplayController *display, BuzzerController *buzzer, LocalMenu *menu, GameManager *gameManager)
{
    pMotors = motors;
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

void RobotController::safetyUpdate()
{
    inputWatchdog();
}

void RobotController::stopAllMotion()
{
    if (pMotors)
    {
        pMotors->stop();
    }
    currentState.leftMotorSpeed = 0;
    currentState.rightMotorSpeed = 0;
}

void RobotController::stopManualMotion()
{
    rcReqLeft = rcReqRight = 0;
    rcBackoffUntil = 0;
    rcWaitRelease = false;
    joyHeld = false;
    lastJoySource = InputSource::NONE;
    stopAllMotion();
}

void RobotController::onOwnershipChanged(InputSource, InputSource newOwner)
{
    // A block program keeps running when the app or remote comes or goes;
    // Blocks mode ends itself (src/blocks/blocks.cpp).
    if (currentState.mode == TopLevelState::BLOCKS)
    {
        currentState.activeOwner = newOwner;
        if (newOwner == InputSource::BLE && pLocalMenu)
            pLocalMenu->reset();
        return;
    }

    // Link changes update who may navigate, but must not capture or cancel the
    // current activity. Movement-owner changes independently stop manual output.
    currentState.activeOwner = newOwner;
}

void RobotController::onMovementOwnerChanged(InputSource, InputSource)
{
    // Changing who may drive must not cancel a mission or change its navigation owner.
    // Stop the current manual output and wait for the new movement owner to send input.
    if (currentState.mode == TopLevelState::RC)
        stopManualMotion();
    else if (currentState.mode == TopLevelState::GAME && joyHeld)
        releaseGameInput();
    joyHeld = false;
    lastJoySource = InputSource::NONE;
}

bool RobotController::hasHeldManualInput(InputSource source) const
{
    return joyHeld && lastJoySource == source &&
           (currentState.mode == TopLevelState::RC || currentState.mode == TopLevelState::GAME);
}

bool RobotController::startFreeRide()
{
    if (currentState.mode == TopLevelState::IDLE)
    {
        stopManualMotion();
        transitionToState(TopLevelState::RC);
    }
    return currentState.mode == TopLevelState::RC;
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
        stopManualMotion();

    currentState.mode = newState;
    joyHeld = false;
    lastJoySource = InputSource::NONE;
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
        if (currentState.mode == TopLevelState::RC)
            stopManualMotion();
        else
        {
            stopAllMotion();
            joyHeld = false;
            lastJoySource = InputSource::NONE;
        }
        break;

    case CommandType::DRIVE_DIRECT:
        if (currentState.mode == TopLevelState::RC && pMotors)
        {
            lastJoyMs = cmd.hasReceivedAt ? cmd.receivedAtMs : millis();
            lastJoySource = cmd.source;
            joyHeld = cmd.drive.leftSpeed != 0 || cmd.drive.rightSpeed != 0;
            rcDrive(cmd.drive.leftSpeed, cmd.drive.rightSpeed);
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
        transitionToState(TopLevelState::RC);
        break;

    case CommandType::EXIT_RC:
        if (currentState.mode == TopLevelState::RC)
        {
            stopAllMotion();
            transitionToState(TopLevelState::IDLE);
        }
        break;

    case CommandType::START_GAME:
        // BLE commands are screened by ControllerManager. The remote-only
        // local menu can start a game directly.
        if (currentState.mode != TopLevelState::BLOCKS &&
            (cmd.source == InputSource::BLE || cmd.source == currentState.activeOwner))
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

    if (event.source == InputSource::BLE && currentState.mode == TopLevelState::IDLE &&
        event.type == InputEventType::JOYSTICK && (event.data.joystick.x || event.data.joystick.y))
        transitionToState(TopLevelState::RC);

    if (event.type == InputEventType::JOYSTICK)
    { // for the input watchdog
        lastJoyMs = event.hasReceivedAt ? event.receivedAtMs : millis();
        lastJoySource = event.source;
        joyHeld = event.data.joystick.x != 0 || event.data.joystick.y != 0;
    }

    if (currentState.mode == TopLevelState::GAME && pGameManager)
    {
        pGameManager->handleInput(event);
        return;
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
            rcDrive((int16_t)lroundf(left), (int16_t)lroundf(right));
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
void RobotController::rcDrive(int16_t left, int16_t right)
{
    if (left == 0 && right == 0)
    {
        stopManualMotion();
        return;
    }

    rcReqLeft = left;
    rcReqRight = right;
    if (!pMotors || rcBackoffUntil)
        return; // during the automatic back-off the joystick is ignored
    if (rcWaitRelease)
        return; // A neutral input clears the wait through stopManualMotion().
    if (rcBlocked)
    {
        const int16_t fwd = (left + right) / 2;
        if (fwd > 0)
        {
            left -= fwd;
            right -= fwd;
        }
    }
    pMotors->driveBSigned(left);
    pMotors->driveASigned(right);
    currentState.leftMotorSpeed = left;
    currentState.rightMotorSpeed = right;
}

void RobotController::rcObstacleUpdate(const SensorSnapshot &sensors)
{
    if (rcBackoffUntil && (long)(millis() - rcBackoffUntil) >= 0)
    { // back-off done: stop and wait for the stick to be let go (then forward is still blocked)
        rcBackoffUntil = 0;
        rcWaitRelease = rcReqLeft != 0 || rcReqRight != 0;
        pMotors->driveBSigned(0);
        pMotors->driveASigned(0);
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
    if (blocked)
        rcNeedRelease = true;
    Serial.printf("[RC] obstacle %s (%d cm)\n", blocked ? "ahead: backing off, forward stopped" : "cleared", d);
    EspNowManager::getInstance().sendFeedback(blocked ? 1 : 0); // remote: short buzz on 1
    if (blocked && pMotors && joyHeld && (rcReqLeft + rcReqRight) > 0 && RC_OBSTACLE_BACKOFF_MS > 0)
    { // new obstacle: back up a little by itself, once
        pMotors->driveBSigned(-RC_OBSTACLE_BACKOFF_SPEED);
        pMotors->driveASigned(-RC_OBSTACLE_BACKOFF_SPEED);
        currentState.leftMotorSpeed = currentState.rightMotorSpeed = -RC_OBSTACLE_BACKOFF_SPEED;
        rcBackoffUntil = millis() + RC_OBSTACLE_BACKOFF_MS;
        if (rcBackoffUntil == 0)
            rcBackoffUntil = 1;
        return;
    }
    rcDrive(rcReqLeft, rcReqRight); // apply / lift the stop now
}

// ------------------------------------------------------------------ input watchdog
// A held control expires even if its sender never transmits a release.
void RobotController::inputWatchdog()
{
    if (!joyHeld)
        return;
    if (currentState.mode != TopLevelState::RC && currentState.mode != TopLevelState::GAME)
    {
        joyHeld = false;
        return;
    }
    uint32_t limit = 0;
    if (lastJoySource == InputSource::ESP_NOW)
        limit = INPUT_TIMEOUT_REMOTE_MS;
    else if (lastJoySource == InputSource::BLE)
        limit = INPUT_TIMEOUT_APP_MS;
    if (!limit || millis() - lastJoyMs < limit)
        return;

    if (currentState.mode == TopLevelState::RC)
    {
        stopManualMotion();
        return;
    }

    releaseGameInput();
}

void RobotController::releaseGameInput()
{
    InputEvent release;
    release.type = InputEventType::JOYSTICK;
    release.source = lastJoySource;
    release.data.joystick.x = 0;
    release.data.joystick.y = 0;
    handleInputEvent(release);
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
