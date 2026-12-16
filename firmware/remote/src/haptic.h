// Vibration motor: non-blocking buzz patterns. Call haptic::update() every loop.
#pragma once
namespace haptic {
void begin();
void shortBuzz();     // one short: ready / button press / obstacle
void heartbeat();     // two quick: paired / drop
void notPaired();     // two long: not paired
void sine();          // soft swell: joystick press
void update();
bool active();
void stop();
void blockUntilDone();  // runs update() until the pattern ends (setup and pairing only)
}  // namespace haptic
