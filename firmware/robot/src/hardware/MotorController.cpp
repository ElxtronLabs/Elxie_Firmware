#include "MotorController.h"
#include <string.h>
#include <Wire.h>
#include <math.h>
#include "../blocks/blocks_config.h" // IMU_YAW_SIGN: one setting for games and Blocks

// MPU6050 registers
static const uint8_t kRegGyroConfig = 0x1B;
static const uint8_t kRegGyroZ = 0x47;

void MotorController::begin()
{
    pinMode(PIN_STBY, OUTPUT);
    pinMode(PIN_AIN1, OUTPUT);
    pinMode(PIN_AIN2, OUTPUT);
    pinMode(PIN_BIN1, OUTPUT);
    pinMode(PIN_BIN2, OUTPUT);
    pinMode(PIN_PWMA, OUTPUT);
    pinMode(PIN_PWMB, OUTPUT);

    digitalWrite(PIN_STBY, LOW);
    enabled = false;
}

// After the sensors are set up (the MPU6050 is awake and its gyro range set).
void MotorController::beginGyro(bool imuPresent)
{
    imuOk = imuPresent;
    if (imuOk)
    {
        // Gyro bias: average while the robot stands still at power-on.
        float sum = 0, v;
        int n = 0;
        for (int i = 0; i < 100; i++)
        {
            if (readGyroZ(v))
            {
                sum += v;
                n++;
            }
            delay(3);
        }
        gyroBias = n ? sum / n : 0;
        Serial.printf("[DRIVE] straight-line hold %s, gyro bias %.2f deg/s\n",
                      DRIVE_HOLD_ENABLE ? "on" : "off", gyroBias);
    }
    else
    {
        Serial.println("[DRIVE] no MPU6050: straight-line hold off, trim only");
    }
}

// ------------------------------------------------------------------ gyro
bool MotorController::readGyroZ(float &dps)
{
    // The range can be changed by the block engine (it sets +-500 deg/s), so read it.
    static uint32_t lastRangeMs = 0;
    if (lastRangeMs == 0 || millis() - lastRangeMs > 2000)
    {
        lastRangeMs = millis() | 1;
        Wire.beginTransmission(ADDR_MPU6050);
        Wire.write(kRegGyroConfig);
        if (Wire.endTransmission(false) == 0 && Wire.requestFrom((int)ADDR_MPU6050, 1) == 1)
        {
            static const float scales[4] = {131.0f, 65.5f, 32.8f, 16.4f};
            gyroScale = scales[(Wire.read() >> 3) & 0x03];
        }
    }
    Wire.beginTransmission(ADDR_MPU6050);
    Wire.write(kRegGyroZ);
    if (Wire.endTransmission(false) != 0)
        return false;
    if (Wire.requestFrom((int)ADDR_MPU6050, 2) != 2)
        return false;
    int16_t raw = (int16_t)((Wire.read() << 8) | Wire.read());
    dps = raw / gyroScale;
    return true;
}

// ------------------------------------------------------------------ driving
static int trimmed(int spd, bool left)
{
    float t = spd >= 0 ? (left ? MOTOR_TRIM_LEFT_FWD : MOTOR_TRIM_RIGHT_FWD)
                       : (left ? MOTOR_TRIM_LEFT_REV : MOTOR_TRIM_RIGHT_REV);
    return (int)lroundf(spd * t);
}

void MotorController::writeWheel(bool left, int spd)
{
    spd = constrain(spd, -255, 255);
    if (left)
        driveMotorB(abs(spd), spd >= 0);
    else
        driveMotorA(abs(spd), spd >= 0);
}

// Straight = both wheels asked for nearly the same speed, same direction, fast enough to matter.
static bool isStraight(int l, int r)
{
    if (l == 0 || r == 0 || (l > 0) != (r > 0))
        return false;
    const int al = abs(l), ar = abs(r);
    if (al < DRIVE_HOLD_MIN_PWM || ar < DRIVE_HOLD_MIN_PWM)
        return false;
    return abs(al - ar) * 8 <= max(al, ar); // within ~12 %
}

void MotorController::apply()
{
    int l = reqLeft, r = reqRight;
    if (holding && !gaveUp)
    {
        // Turned left (yaw > 0) -> push the left wheel, hold back the right one. In signed
        // wheel speeds this is the same going forward or backward.
        int c = (int)lroundf(constrain(DRIVE_HOLD_KP * yaw, (float)-DRIVE_HOLD_MAX, (float)DRIVE_HOLD_MAX));
        l += c;
        r -= c;
        // never flip a wheel's direction because of the correction
        if ((l > 0) != (reqLeft > 0))
            l = 0;
        if ((r > 0) != (reqRight > 0))
            r = 0;
    }
    outLeft = (int16_t)constrain(trimmed(l, true), -255, 255);
    outRight = (int16_t)constrain(trimmed(r, false), -255, 255);
    if (reqLeft == 0 && reqRight == 0)
    {
        outLeft = outRight = 0;
    }
    enable();
    writeWheel(true, outLeft);
    writeWheel(false, outRight);
}

void MotorController::driveASigned(int spd)
{
    reqRight = (int16_t)constrain(spd, -255, 255);
    if (!isStraight(reqLeft, reqRight))
        holding = false;
    apply();
}

void MotorController::driveBSigned(int spd)
{
    reqLeft = (int16_t)constrain(spd, -255, 255);
    if (!isStraight(reqLeft, reqRight))
        holding = false;
    apply();
}

bool MotorController::yawRate(float &dps) const
{
    if (!imuOk || lastRateMs == 0 || millis() - lastRateMs > 100)
        return false;
    dps = lastRateDps;
    return true;
}

void MotorController::update()
{
    const uint32_t nowMs = millis();
    if (nowMs - lastUpdateMs < 10) // 100 Hz
        return;
    lastUpdateMs = nowMs;

    float gz = 0;
    const bool haveGyro = imuOk && readGyroZ(gz);
    const uint32_t nowUs = micros();
    float dt = lastGyroUs ? (nowUs - lastGyroUs) / 1e6f : 0;
    lastGyroUs = nowUs;
    if (dt <= 0 || dt > 0.1f)
        dt = 0.01f;

    if (haveGyro)
    {
        lastRateDps = (gz - gyroBias) * IMU_YAW_SIGN;
        lastRateMs = nowMs | 1;
    }

    const bool still = reqLeft == 0 && reqRight == 0;
    if (haveGyro && still)
    {
        // Keep learning the bias while parked (temperature drift), never while moving.
        if (!stillSinceMs)
            stillSinceMs = nowMs | 1;
        if (nowMs - stillSinceMs > 1000 && fabsf(gz - gyroBias) < 2.0f)
            gyroBias += 0.01f * (gz - gyroBias);
    }
    else
    {
        stillSinceMs = 0;
    }

    const bool straight = DRIVE_HOLD_ENABLE && holdOn && haveGyro && isStraight(reqLeft, reqRight);
    if (straight)
    {
        if (!holding)
        { // new straight run: this heading is the one to keep
            holding = true;
            gaveUp = false;
            yaw = 0;
        }
        float rate = (gz - gyroBias) * IMU_YAW_SIGN; // + = turning left
        if (fabsf(rate) > 0.3f)
            yaw += rate * dt;
        if (!gaveUp && fabsf(yaw) > DRIVE_HOLD_GIVEUP_DEG)
        {
            gaveUp = true; // stuck, pushed, or IMU_YAW_SIGN wrong: don't fight it
            Serial.printf("[DRIVE] heading hold gave up (%.0f deg off). If this happens on a clear floor, run \"yawtest\"\n", yaw);
        }
        apply();
    }
    else if (holding)
    {
        holding = false;
        apply();
    }

    if (debug && nowMs - lastDebugMs >= 200)
    {
        lastDebugMs = nowMs;
        Serial.printf("[RC] ask L%4d R%4d | out L%4d R%4d | hold %s yaw %+5.1f | gyro %+6.1f dps\n",
                      reqLeft, reqRight, outLeft, outRight,
                      holding ? (gaveUp ? "gave-up" : "on") : "off", yaw,
                      haveGyro ? (gz - gyroBias) * IMU_YAW_SIGN : 0.0f);
    }
}

void MotorController::driveMotorA(int speed, bool forward)
{
    if (MOTOR_A_INVERT)
        forward = !forward;
    digitalWrite(PIN_AIN1, forward ? HIGH : LOW);
    digitalWrite(PIN_AIN2, forward ? LOW : HIGH);
    analogWrite(PIN_PWMA, constrain(speed, 0, 255));
}

void MotorController::driveMotorB(int speed, bool forward)
{
    if (MOTOR_B_INVERT)
        forward = !forward;
    digitalWrite(PIN_BIN1, forward ? HIGH : LOW);
    digitalWrite(PIN_BIN2, forward ? LOW : HIGH);
    analogWrite(PIN_PWMB, constrain(speed, 0, 255));
}

void MotorController::stop()
{
    reqLeft = reqRight = outLeft = outRight = 0;
    holding = false;
    analogWrite(PIN_PWMA, 0);
    analogWrite(PIN_PWMB, 0);
    digitalWrite(PIN_STBY, LOW);
    enabled = false;
}

void MotorController::enable()
{
    digitalWrite(PIN_STBY, HIGH);
    enabled = true;
}

void MotorController::handleMove(const char *direction, int speed)
{
    speed = constrain(speed, 0, 255);

    if (strcmp(direction, "forward") == 0 || strcmp(direction, "front") == 0)
    {
        driveBSigned(speed);
        driveASigned(speed);
    }
    else if (strcmp(direction, "backward") == 0 || strcmp(direction, "back") == 0)
    {
        driveBSigned(-speed);
        driveASigned(-speed);
    }
    else if (strcmp(direction, "right") == 0)
    {
        driveBSigned(speed);
        driveASigned(0);
    }
    else if (strcmp(direction, "left") == 0)
    {
        driveBSigned(0);
        driveASigned(speed);
    }
    else
    {
        Serial.print("Unknown movement direction: ");
        Serial.println(direction);
    }
}

// ------------------------------------------------------------------ USB checks
bool MotorController::serialCommand(const char *line)
{
    if (!strcmp(line, "rcdebug"))
    {
        debug = !debug;
        Serial.printf("RCDEBUG %s: wheel values 5x a second while driving (type rcdebug again to stop)\n",
                      debug ? "on" : "off");
        return true;
    }
    if (!strcmp(line, "yawtest"))
    {
        yawTest();
        return true;
    }
    if (!strcmp(line, "drivetest"))
    {
        driveTest();
        return true;
    }
    if (!strcmp(line, "dirtest") || !strcmp(line, "dirtest left") || !strcmp(line, "dirtest right"))
    {
        dirTest(line[7] == ' ' ? line + 8 : "");
        return true;
    }
    return false;
}

// Checks MOTOR_A_INVERT / MOTOR_B_INVERT: spins each wheel FORWARD for 1 s, one at a time.
// Lift Elxie so the wheels turn freely, and watch which way each one rolls.
void MotorController::dirTest(const char *which)
{
    stop();
    const bool doLeft = strcmp(which, "right") != 0, doRight = strcmp(which, "left") != 0;
    Serial.println("DIRTEST lift Elxie so the wheels are off the table. Each wheel should roll FORWARD:");
    Serial.println("DIRTEST the top of the wheel moves towards the front (the distance-sensor eyes).");
    for (int pass = 0; pass < 2; pass++)
    {
        const bool left = pass == 0;
        if ((left && !doLeft) || (!left && !doRight))
            continue;
        delay(1500);
        Serial.printf("DIRTEST %s wheel now (1 s)... if it rolls BACKWARD, set %s to %d in config/BoardConfig.h (now %d)\n",
                      left ? "LEFT" : "RIGHT", left ? "MOTOR_B_INVERT" : "MOTOR_A_INVERT",
                      left ? !MOTOR_B_INVERT : !MOTOR_A_INVERT, left ? MOTOR_B_INVERT : MOTOR_A_INVERT);
        enable(); // the motor driver sleeps (STBY low) after stop()
        writeWheel(left, 140);
        delay(1000);
        writeWheel(left, 0);
    }
    stop();
    Serial.println("DIRTEST done. If only one wheel was wrong, change only its setting and flash the robot again.");
}

// Checks IMU_YAW_SIGN: the robot is turned LEFT by hand; the angle must come out positive.
void MotorController::yawTest()
{
    if (!imuOk)
    {
        Serial.println("YAWTEST no MPU6050 found");
        return;
    }
    stop();
    Serial.println("YAWTEST keep Elxie still on the table...");
    float sum = 0, v;
    int n = 0;
    for (int i = 0; i < 150; i++)
    {
        if (readGyroZ(v))
        {
            sum += v;
            n++;
        }
        delay(4);
    }
    const float bias = n ? sum / n : 0;
    Serial.println("YAWTEST now turn Elxie LEFT (anticlockwise, seen from above) about a quarter turn, within 6 s");
    float angle = 0;
    uint32_t last = micros(), lastPrint = 0;
    const uint32_t start = millis();
    while (millis() - start < 6000)
    {
        if (readGyroZ(v))
        {
            uint32_t now = micros();
            float dt = (now - last) / 1e6f;
            last = now;
            float r = (v - bias) * IMU_YAW_SIGN;
            if (fabsf(r) > 0.3f)
                angle += r * dt;
        }
        if (millis() - lastPrint > 500)
        {
            lastPrint = millis();
            Serial.printf("YAWTEST angle %+.0f deg\n", angle);
        }
        delay(5);
    }
    if (fabsf(angle) < 30)
        Serial.printf("YAWTEST RESULT turned only %.0f deg: try again, turn further\n", angle);
    else if (angle > 0)
        Serial.printf("YAWTEST RESULT OK: left turn reads %+.0f deg, IMU_YAW_SIGN (%+d) is right\n", angle, IMU_YAW_SIGN);
    else
        Serial.printf("YAWTEST RESULT WRONG: left turn reads %+.0f deg. Set IMU_YAW_SIGN to (%+d) in src/blocks/blocks_config.h\n",
                      angle, -IMU_YAW_SIGN);
}

// Drives straight forward, then backward, WITHOUT the gyro hold, and reports the pull.
void MotorController::driveTest()
{
    Serial.println("DRIVETEST Elxie drives forward 1.5 s, then back 1.5 s. Clear floor, 1 m free in front.");
    delay(2000);
    const bool wasOn = holdOn;
    holdOn = false;
    float drift[2] = {0, 0};
    for (int pass = 0; pass < 2; pass++)
    {
        const int spd = pass == 0 ? 160 : -160;
        float angle = 0, v;
        uint32_t last = micros();
        driveBSigned(spd);
        driveASigned(spd);
        const uint32_t start = millis();
        while (millis() - start < 1500)
        {
            if (imuOk && readGyroZ(v))
            {
                uint32_t now = micros();
                float dt = (now - last) / 1e6f;
                last = now;
                float r = (v - gyroBias) * IMU_YAW_SIGN;
                if (fabsf(r) > 0.3f)
                    angle += r * dt;
            }
            delay(5);
        }
        stop();
        drift[pass] = angle;
        delay(700);
    }
    holdOn = wasOn;
    if (!imuOk)
    {
        Serial.println("DRIVETEST no MPU6050: watch which way it pulls; lower the faster wheel's trim");
        return;
    }
    for (int pass = 0; pass < 2; pass++)
    {
        const float a = drift[pass];
        const char *dir = pass == 0 ? "FORWARD " : "BACKWARD";
        if (fabsf(a) < 3)
            Serial.printf("DRIVETEST %s straight (%+.0f deg)\n", dir, a);
        else
        {
            // Forward: turning left = the right wheel is faster. Backward it is the other way:
            // turning left (nose anticlockwise) = the left wheel runs back faster.
            const bool rightFaster = pass == 0 ? a > 0 : a < 0;
            Serial.printf("DRIVETEST %s nose turns %s by %.0f deg: %s wheel is faster -> lower MOTOR_TRIM_%s_%s (try 0.95)\n",
                          dir, a > 0 ? "LEFT" : "RIGHT", fabsf(a), rightFaster ? "right" : "left",
                          rightFaster ? "RIGHT" : "LEFT", pass == 0 ? "FWD" : "REV");
        }
    }
    Serial.println("DRIVETEST note: the gyro hold corrects this while driving anyway; trim only helps if the pull is large");
}
