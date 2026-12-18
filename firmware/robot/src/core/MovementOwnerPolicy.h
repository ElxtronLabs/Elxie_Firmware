#pragma once

#include "RobotTypes.h"

// The hand remote has priority for movement whenever it is connected. BLE remains
// available for app navigation and mission selection.
inline InputSource movementOwner(bool bleConnected, bool remoteConnected) {
  if (remoteConnected) return InputSource::ESP_NOW;
  if (bleConnected) return InputSource::BLE;
  return InputSource::NONE;
}

inline bool allowsMovement(InputSource source, bool bleConnected, bool remoteConnected) {
  const InputSource owner = movementOwner(bleConnected, remoteConnected);
  return owner != InputSource::NONE && source == owner;
}

inline bool allowsNavigation(InputSource source, bool bleConnected) {
  if (source == InputSource::BLE) return bleConnected;
  if (source == InputSource::ESP_NOW) return !bleConnected;
  return false;
}
