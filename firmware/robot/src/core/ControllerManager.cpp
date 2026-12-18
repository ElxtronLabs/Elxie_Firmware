#include "ControllerManager.h"
#include "RobotController.h"
#include "InputOwnerPolicy.h"
#include "MovementOwnerPolicy.h"
#include <Arduino.h>

void ControllerManager::begin(RobotController *controller)
{
    robotController = controller;
    activeOwner = InputSource::NONE;
    movementOwner = InputSource::NONE;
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

void ControllerManager::processCommand(const RobotCommand &cmd)
{
    const bool isStop = cmd.type == CommandType::STOP_MOTORS;
    const bool isMovement = cmd.type == CommandType::DRIVE_DIRECT;
    const bool allowed = isStop
        ? (cmd.source == InputSource::BLE ? bleConnected : cmd.source == InputSource::ESP_NOW && espNowConnected)
        : isMovement
            ? allowsMovement(cmd.source, bleConnected, espNowConnected)
            : cmd.source == InputSource::BLE && bleConnected;
    if (!allowed)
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
    const bool allowed = joystick
        ? allowsMovement(event.source, bleConnected, espNowConnected)
        : allowsNavigation(event.source, bleConnected);
    if (!allowed)
    {
        return;
    }

    if (robotController)
    {
        robotController->handleInputEvent(event);
    }
}
