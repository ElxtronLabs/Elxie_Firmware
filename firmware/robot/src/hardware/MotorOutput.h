#pragma once

// Sole robot motor output gate and low-level owner of TB6612 pins/PWM.
namespace motor_output {

void begin();
void request(int leftPwm, int rightPwm);
void requestWheel(bool left, int signedPwm);
void enable();
void stop();
void brake();
void latchFault();
bool faulted();
void clearFault();  // only after recovery is verified and a fresh run is requested

}  // namespace motor_output
