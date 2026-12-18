#ifndef CONTROLLER_MANAGER_H
#define CONTROLLER_MANAGER_H

#include "../core/RobotTypes.h"
#include "../core/RobotState.h"
#include "../core/RobotCommand.h"
#include "../core/InputEvent.h"
#include "OwnerState.h"

class RobotController; // Forward declaration

class ControllerManager
{
public:
    void begin(RobotController *controller);
    // Remote is the default owner; a connected app never takes control by connecting (FREE_RIDE.md §4).
    // The app owns control only between grantApp() and revokeApp(), and loses it with its link.
    void update(bool bleConnected, bool espNowConnected);
    void grantApp();  // explicit, confirmed by the parent: app becomes the owner
    void revokeApp(); // control goes back to the remote (or nobody)
    bool appHoldsControl() const { return state.appHoldsControl(); }
    bool takeAppLinkLost() { return state.takeAppLinkLost(); } // true once after the app owner's link dropped

    InputSource getActiveOwner() const { return state.owner(); }
    bool isInputAllowed(InputSource source) const;

    void processCommand(const RobotCommand &cmd);
    void processInputEvent(const InputEvent &event);

private:
    void changed(InputSource previous);

    RobotController *robotController = nullptr;
    OwnerState state;
};

#endif // CONTROLLER_MANAGER_H
