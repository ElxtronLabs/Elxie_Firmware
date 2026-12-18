#ifndef OWNER_STATE_H
#define OWNER_STATE_H

#include "RobotTypes.h"

// Who owns manual control (contracts/product/FREE_RIDE.md §4). Pure logic, tested on the host.
// The remote is the default owner. A connected app never owns by connecting: only grantApp()
// (explicit, parent-confirmed) makes it the owner, and a remote that connects meanwhile does not
// take it back. The app loses control with revokeApp() or when its link drops.
// Every call returns true if the owner changed.
class OwnerState
{
public:
    InputSource owner() const { return owner_; }
    bool appHoldsControl() const { return appControl_; }

    bool update(bool bleConnected, bool remoteConnected)
    {
        ble_ = bleConnected;
        remote_ = remoteConnected;
        if (appControl_ && !bleConnected)
        {
            appControl_ = false;
            appLost_ = true;
        }
        return settle();
    }
    bool grantApp()
    {
        if (appControl_ || !ble_)
            return false;
        appControl_ = true;
        appLost_ = false;
        return settle();
    }
    bool revokeApp()
    {
        if (!appControl_)
            return false;
        appControl_ = false;
        return settle();
    }
    bool takeAppLinkLost()
    {
        const bool v = appLost_;
        appLost_ = false;
        return v;
    }

private:
    bool settle()
    {
        const InputSource target = appControl_ ? InputSource::BLE : remote_ ? InputSource::ESP_NOW : InputSource::NONE;
        if (target == owner_)
            return false;
        owner_ = target;
        return true;
    }

    InputSource owner_ = InputSource::NONE;
    bool appControl_ = false;
    bool appLost_ = false;
    bool ble_ = false;
    bool remote_ = false;
};

#endif // OWNER_STATE_H
