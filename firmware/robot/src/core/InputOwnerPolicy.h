#pragma once

#include "RobotTypes.h"

// A newly connected peer must not displace the current input owner. If the owner
// disconnects, fall back to the remaining connected peer; ownership transition
// handling stops current motion before that peer can command it.
inline InputSource connectedInputOwner(InputSource current, bool bleConnected, bool remoteConnected) {
  if (current == InputSource::BLE && bleConnected) return InputSource::BLE;
  if (current == InputSource::ESP_NOW && remoteConnected) return InputSource::ESP_NOW;
  if (bleConnected) return InputSource::BLE;
  if (remoteConnected) return InputSource::ESP_NOW;
  return InputSource::NONE;
}
