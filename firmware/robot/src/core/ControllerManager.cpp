#include "ControllerManager.h"
#include "RobotController.h"
#include <Arduino.h>

void ControllerManager::begin(RobotController *controller)
{
    robotController = controller;
    state = OwnerState();
}

void ControllerManager::update(bool bleConnected, bool espNowConnected)
{
    const InputSource previous = state.owner();
    if (state.update(bleConnected, espNowConnected))
        changed(previous);
}

void ControllerManager::grantApp()
{
    const InputSource previous = state.owner();
    if (state.grantApp())
        changed(previous);
}

void ControllerManager::revokeApp()
{
    const InputSource previous = state.owner();
    if (state.revokeApp())
        changed(previous);
}

void ControllerManager::changed(InputSource previous)
{
    Serial.printf("[ControllerManager] Ownership transition: %d -> %d\n", (int)previous, (int)state.owner());
    if (robotController)
        robotController->onOwnershipChanged(previous, state.owner());
}

bool ControllerManager::isInputAllowed(InputSource source) const
{
    if (state.owner() == InputSource::NONE)
        return false;

    return source == state.owner();
}

void ControllerManager::processCommand(const RobotCommand &cmd)
{
    if (!isInputAllowed(cmd.source))
    {
        Serial.printf("[ControllerManager] Command rejected from source %d (active owner: %d)\n", (int)cmd.source, (int)state.owner());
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
