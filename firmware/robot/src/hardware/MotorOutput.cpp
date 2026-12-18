#include "MotorOutput.h"

#include <Arduino.h>

#include "../config/BoardConfig.h"

namespace motor_output {
namespace {

bool g_faulted = false;
int g_leftPwm = 0;
int g_rightPwm = 0;

void writeMotor(int pwmPin, int in1Pin, int in2Pin, bool invert, int signedPwm) {
  signedPwm = constrain(signedPwm, -255, 255);
  bool forward = signedPwm >= 0;
  if (invert) forward = !forward;
  digitalWrite(in1Pin, forward ? HIGH : LOW);
  digitalWrite(in2Pin, forward ? LOW : HIGH);
  analogWrite(pwmPin, abs(signedPwm));
}

void applyRequested() {
  if (g_faulted) {
    analogWrite(PIN_PWMA, 0);
    analogWrite(PIN_PWMB, 0);
    digitalWrite(PIN_STBY, LOW);
    return;
  }
  digitalWrite(PIN_STBY, HIGH);
  writeMotor(PIN_PWMB, PIN_BIN1, PIN_BIN2, MOTOR_B_INVERT != 0, g_leftPwm);
  writeMotor(PIN_PWMA, PIN_AIN1, PIN_AIN2, MOTOR_A_INVERT != 0, g_rightPwm);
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

void request(int leftPwm, int rightPwm) {
  if (g_faulted) return;
  g_leftPwm = constrain(leftPwm, -255, 255);
  g_rightPwm = constrain(rightPwm, -255, 255);
  applyRequested();
}

void requestWheel(bool left, int signedPwm) {
  if (g_faulted) return;
  if (left) g_leftPwm = constrain(signedPwm, -255, 255);
  else g_rightPwm = constrain(signedPwm, -255, 255);
  applyRequested();
}

void enable() {
  if (!g_faulted) digitalWrite(PIN_STBY, HIGH);
}

void stop() {
  g_leftPwm = 0;
  g_rightPwm = 0;
  analogWrite(PIN_PWMA, 0);
  analogWrite(PIN_PWMB, 0);
  digitalWrite(PIN_STBY, LOW);
}

void brake() {
  if (g_faulted) {
    stop();
    return;
  }
  g_leftPwm = 0;
  g_rightPwm = 0;
  digitalWrite(PIN_STBY, HIGH);
  digitalWrite(PIN_AIN1, HIGH);
  digitalWrite(PIN_AIN2, HIGH);
  analogWrite(PIN_PWMA, 255);
  digitalWrite(PIN_BIN1, HIGH);
  digitalWrite(PIN_BIN2, HIGH);
  analogWrite(PIN_PWMB, 255);
}

void latchFault() {
  g_faulted = true;
  stop();
}

bool faulted() { return g_faulted; }

void clearFault() {
  stop();
  g_faulted = false;
}

}  // namespace motor_output
