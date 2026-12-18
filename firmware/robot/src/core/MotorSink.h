#ifndef MOTOR_SINK_H
#define MOTOR_SINK_H

#include "MotionGate.h"
#include "../hardware/MotorController.h"

// Connects the motion gate to the motor driver (motor B = left wheel, motor A = right wheel).
class MotorSink : public MotionSink
{
public:
    void begin(MotorController *motors) { pMotors = motors; }
    void setWheels(int16_t left, int16_t right) override
    {
        if (!pMotors)
            return;
        pMotors->driveBSigned(left);
        pMotors->driveASigned(right);
    }
    void stopWheels() override
    {
        if (pMotors)
            pMotors->stop();
    }

private:
    MotorController *pMotors = nullptr;
};

#endif // MOTOR_SINK_H
