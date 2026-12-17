#include "MotorOutput.h"

#include <Arduino.h>

#include "../config/BoardConfig.h"

namespace motor_output {
namespace {

void writeMotor(int pwmPin, int in1Pin, int in2Pin, bool invert, int signedPwm) {
  signedPwm = constrain(signedPwm, -255, 255);
  const bool forward = (signedPwm >= 0) != invert;
  digitalWrite(in1Pin, forward ? HIGH : LOW);
  digitalWrite(in2Pin, forward ? LOW : HIGH);
  analogWrite(pwmPin, abs(signedPwm));
}

}  // namespace

void begin() {
  pinMode(PIN_STBY, OUTPUT);
  pinMode(PIN_AIN1, OUTPUT);
  pinMode(PIN_AIN2, OUTPUT);
  pinMode(PIN_BIN1, OUTPUT);
  pinMode(PIN_BIN2, OUTPUT);
  pinMode(PIN_PWMA, OUTPUT);
  pinMode(PIN_PWMB, OUTPUT);
  stop();
}

void writeWheel(bool left, int signedPwm) {
  if (left) {
    writeMotor(PIN_PWMB, PIN_BIN1, PIN_BIN2, MOTOR_B_INVERT != 0, signedPwm);
  } else {
    writeMotor(PIN_PWMA, PIN_AIN1, PIN_AIN2, MOTOR_A_INVERT != 0, signedPwm);
  }
}

void enable() { digitalWrite(PIN_STBY, HIGH); }

void stop() {
  analogWrite(PIN_PWMA, 0);
  analogWrite(PIN_PWMB, 0);
  digitalWrite(PIN_STBY, LOW);
}

void brake() {
  digitalWrite(PIN_STBY, HIGH);
  digitalWrite(PIN_AIN1, HIGH);
  digitalWrite(PIN_AIN2, HIGH);
  analogWrite(PIN_PWMA, 255);
  digitalWrite(PIN_BIN1, HIGH);
  digitalWrite(PIN_BIN2, HIGH);
  analogWrite(PIN_PWMB, 255);
}

}  // namespace motor_output
