// ESP-NOW link to the paired robot: joystick packets out, alerts in, pairing at power-on.
#pragma once
#include <stdint.h>

#include "inputs.h"

namespace radio {

// Starts ESP-NOW and picks the robot (saved by pairing). If wantPairing, first looks for a
// robot in pairing mode for 30 s. Returns linked().
bool begin(bool wantPairing);
bool linked();                  // false = not paired: nothing is sent
const uint8_t* robotMac();

void sendCommand(const inputs::Stick& s, const inputs::Raw& r);
void sendStatus(uint16_t battMv, uint8_t battPct);   // "ELXS"
void sendInfo();                                    // "ELXI": firmware version + stick settings

// Last alert from the robot (ALERT_*), once per change; false if none new.
bool takeAlert(uint8_t* alert);

}  // namespace radio
