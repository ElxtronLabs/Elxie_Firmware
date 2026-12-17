#pragma once

// Sole low-level owner of the robot's TB6612 motor pins and PWM outputs.
namespace motor_output {

void begin();
void writeWheel(bool left, int signedPwm);
void enable();
void stop();
void brake();

}  // namespace motor_output
