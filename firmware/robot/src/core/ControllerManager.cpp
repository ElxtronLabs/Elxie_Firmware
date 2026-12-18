#include "ControllerManager.h"
#include "RobotController.h"
#include "InputOwnerPolicy.h"
#include <Arduino.h>

void ControllerManager::begin(RobotController *controller)
{
    robotController = controller;
    activeOwner = InputSource::NONE;
}

void ControllerManager::update(bool bleConnected, bool espNowConnected)
{
    const InputSource targetOwner = connectedInputOwner(activeOwner, bleConnected, espNowConnected);

    // A newly connected peer cannot displace the current owner or interrupt its
    // activity. Notify the controller only when ownership actually changes.
    if (targetOwner != activeOwner)
    {
        transitionOwner(targetOwner);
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
    if (!isInputAllowed(cmd.source))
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
    if (!isInputAllowed(event.source))
    {
        return;
    }

    if (robotController)
    {
        robotController->handleInputEvent(event);
    }
}
