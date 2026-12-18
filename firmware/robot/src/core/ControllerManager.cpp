#include "ControllerManager.h"
#include "RobotController.h"
#include "InputOwnerPolicy.h"
#include "MovementOwnerPolicy.h"
#include "../config/BoardConfig.h"
#include <Arduino.h>

void ControllerManager::begin(RobotController *controller)
{
    robotController = controller;
    activeOwner = InputSource::NONE;
    movementOwner = InputSource::NONE;
    remoteTakeover = RemoteTakeover{};
    awaitingAppInputAfterHandoff = false;
    bleConnected = false;
    espNowConnected = false;
}

void ControllerManager::update(bool bleConnected, bool espNowConnected)
{
    this->bleConnected = bleConnected;
    this->espNowConnected = espNowConnected;
    const InputSource targetOwner = connectedInputOwner(activeOwner, bleConnected, espNowConnected);

    // A newly connected peer cannot displace the current owner or interrupt its
    // activity. Notify the controller only when ownership actually changes.
    if (targetOwner != activeOwner)
    {
        transitionOwner(targetOwner);
    }

    const InputSource targetMovementOwner = ::movementOwner(bleConnected, espNowConnected);
    if (targetMovementOwner != movementOwner)
    {
        const InputSource previous = movementOwner;
        movementSourceChangedAtMs = millis();
        awaitingAppInputAfterHandoff = previous == InputSource::ESP_NOW && targetMovementOwner == InputSource::BLE;
        remoteTakeover.onSourceChanged(targetMovementOwner,
            previous == InputSource::BLE && robotController && robotController->hasHeldManualInput(InputSource::BLE));
        movementOwner = targetMovementOwner;
        if (robotController)
            robotController->onMovementOwnerChanged(previous, targetMovementOwner);
    }
}

void ControllerManager::transitionOwner(InputSource newOwner)
{
    InputSource oldOwner = activeOwner;
    activeOwner = newOwner;

    Serial.printf("[ControllerManager] Ownership transition: %d -> %d\n", (int)oldOwner, (int)newOwner);

    if (robotController)
    {
        robotController->onOwnershipChanged(oldOwner, newOwner);
    }
}

bool ControllerManager::isInputAllowed(InputSource source) const
{
    if (activeOwner == InputSource::NONE)
        return false;

    return source == activeOwner;
}

bool ControllerManager::isFreshInput(InputSource source, uint32_t receivedAtMs, bool hasReceivedAt) const
{
    if (!hasReceivedAt)
        return false;
    const uint32_t maxAgeMs = source == InputSource::ESP_NOW ? INPUT_TIMEOUT_REMOTE_MS : INPUT_TIMEOUT_APP_MS;
    return isWithinFreshnessWindow(receivedAtMs, millis(), maxAgeMs);
}

bool ControllerManager::acceptsAppAfterHandoff(uint32_t receivedAtMs)
{
    if (awaitingAppInputAfterHandoff)
    {
        const uint32_t now = millis();
        if (now - receivedAtMs >= now - movementSourceChangedAtMs)
            return false;
        awaitingAppInputAfterHandoff = false;
    }
    return true;
}

void ControllerManager::processCommand(const RobotCommand &cmd)
{
    const bool isStop = cmd.type == CommandType::STOP_MOTORS;
    const bool isMovement = cmd.type == CommandType::DRIVE_DIRECT;
    const bool fresh = isFreshInput(cmd.source, cmd.receivedAtMs, cmd.hasReceivedAt);
    const bool allowed = isStop
        ? (cmd.source == InputSource::BLE ? bleConnected : cmd.source == InputSource::ESP_NOW && espNowConnected)
        : isMovement
            ? cmd.hasReceivedAt && allowsFreshMovement(cmd.source, bleConnected, espNowConnected,
                  cmd.receivedAtMs, millis(),
                  cmd.source == InputSource::ESP_NOW ? INPUT_TIMEOUT_REMOTE_MS : INPUT_TIMEOUT_APP_MS)
            : cmd.source == InputSource::BLE && bleConnected && fresh;
    if (!allowed || (isMovement && cmd.source == InputSource::BLE && !acceptsAppAfterHandoff(cmd.receivedAtMs)))
    {
        Serial.printf("[ControllerManager] Command rejected from source %d (active owner: %d)\n", (int)cmd.source, (int)activeOwner);
        return;
    }

    if (robotController)
    {
        robotController->handleCommand(cmd);
    }
}

void ControllerManager::processInputEvent(const InputEvent &event)
{
    const bool joystick = event.type == InputEventType::JOYSTICK;
    const uint32_t maxAgeMs = event.source == InputSource::ESP_NOW ? INPUT_TIMEOUT_REMOTE_MS : INPUT_TIMEOUT_APP_MS;
    const bool allowed = joystick
        ? event.hasReceivedAt && allowsFreshMovement(event.source, bleConnected, espNowConnected,
              event.receivedAtMs, millis(), maxAgeMs)
        : allowsFreshNavigation(event.source, bleConnected, event.receivedAtMs, millis(),
              maxAgeMs) && event.hasReceivedAt;
    if (!allowed)
    {
        return;
    }

    if (joystick)
    {
        if (event.source == InputSource::BLE && !acceptsAppAfterHandoff(event.receivedAtMs))
            return;
        const bool neutral = event.data.joystick.x == 0 && event.data.joystick.y == 0;
        if (!remoteTakeover.accepts(event.source, neutral))
            return;
    }

    if (robotController)
    {
        robotController->handleInputEvent(event);
    }
}
