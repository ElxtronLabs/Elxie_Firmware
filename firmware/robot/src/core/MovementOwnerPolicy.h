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

inline bool isWithinFreshnessWindow(uint32_t receivedAtMs, uint32_t nowMs, uint32_t maxAgeMs) {
  return static_cast<uint32_t>(nowMs - receivedAtMs) < maxAgeMs;
}

class RemoteTakeover
{
public:
  void onSourceChanged(InputSource next, bool appWasDriving)
  {
    needsCenter = next == InputSource::ESP_NOW && appWasDriving;
  }

  bool accepts(InputSource source, bool neutral)
  {
    if (source != InputSource::ESP_NOW || !needsCenter)
      return true;
    if (neutral)
      needsCenter = false;
    return false; // Center only rearms the remote. A later input can drive.
  }

private:
  bool needsCenter = false;
};

inline bool allowsFreshMovement(InputSource source, bool bleConnected, bool remoteConnected,
                                uint32_t receivedAtMs, uint32_t nowMs, uint32_t maxAgeMs) {
  return allowsMovement(source, bleConnected, remoteConnected) &&
         isWithinFreshnessWindow(receivedAtMs, nowMs, maxAgeMs);
}

inline bool allowsFreshNavigation(InputSource source, bool bleConnected, uint32_t receivedAtMs,
                                  uint32_t nowMs, uint32_t maxAgeMs) {
  return allowsNavigation(source, bleConnected) &&
         isWithinFreshnessWindow(receivedAtMs, nowMs, maxAgeMs);
}
