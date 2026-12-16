#ifndef MOTOR_CONTROLLER_H
#define MOTOR_CONTROLLER_H

#include <stdint.h>
#include <Arduino.h>
#include "../config/BoardConfig.h"

// Motor A = RIGHT wheel, motor B = LEFT wheel (see BoardConfig.h).
// Free Ride, app driving and every game drive through driveASigned / driveBSigned. Those set
// what is asked for; the controller adds the gyro straight-line hold and the per-wheel trim
// before the PWM goes out. Call update() every loop pass (not in Blocks mode: the block
// engine drives the motors itself, see src/blocks/motors.cpp).
class MotorController
{
public:
    void begin();
    void beginGyro(bool imuPresent); // after the sensors are set up
    void update();
    void driveMotorA(int speed, bool forward); // raw, no hold, no trim
    void driveMotorB(int speed, bool forward); // raw, no hold, no trim
    void driveASigned(int spd);                // -255..255, right wheel
    void driveBSigned(int spd);                // -255..255, left wheel
    void handleMove(const char *direction, int speed);
    void stop();
    void enable();

    // USB checks: "rcdebug" (live drive values on/off), "yawtest", "drivetest".
    // Returns true if the line was one of them.
    bool serialCommand(const char *line);

private:
    void apply();
    void writeWheel(bool left, int spd);
    bool readGyroZ(float &dps);
    void dirTest(const char *which);   // "dirtest": each wheel forward in turn, says which setting to change
    void yawTest();
    void driveTest();

    bool enabled = false;
    bool imuOk = false;
    float gyroScale = 65.5f; // LSB per deg/s, read from the MPU's range register
    float gyroBias = 0;
    uint32_t lastGyroUs = 0;
    uint32_t lastUpdateMs = 0;
    uint32_t stillSinceMs = 0;

    int16_t reqLeft = 0, reqRight = 0; // what the game / joystick asks for
    int16_t outLeft = 0, outRight = 0; // what goes to the wheels
    bool holdOn = true;                // off during drivetest
    bool holding = false;
    bool gaveUp = false;
    float yaw = 0; // degrees turned since the hold started, + = left

    bool debug = false;
    uint32_t lastDebugMs = 0;
};

#endif // MOTOR_CONTROLLER_H
