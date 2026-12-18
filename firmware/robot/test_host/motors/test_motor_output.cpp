#include <assert.h>

#include <map>

#include <Arduino.h>

#include "../../src/config/BoardConfig.h"
#include "../../src/hardware/MotorOutput.h"

static std::map<int, int> modes;
static std::map<int, int> digital;
static std::map<int, int> pwm;

void pinMode(uint8_t pin, uint8_t mode) { modes[pin] = mode; }
void digitalWrite(uint8_t pin, uint8_t value) { digital[pin] = value; }
void analogWrite(uint8_t pin, int value) { pwm[pin] = value; }

int main() {
  motor_output::begin();
  assert(modes[PIN_STBY] == OUTPUT);
  assert(modes[PIN_AIN1] == OUTPUT && modes[PIN_AIN2] == OUTPUT);
  assert(modes[PIN_BIN1] == OUTPUT && modes[PIN_BIN2] == OUTPUT);
  assert(modes[PIN_PWMA] == OUTPUT && modes[PIN_PWMB] == OUTPUT);
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0);
  assert(digital[PIN_STBY] == LOW);

  motor_output::request(160, -120);
  assert(pwm[PIN_PWMB] == 160 && pwm[PIN_PWMA] == 120);
  assert(digital[PIN_BIN1] == LOW && digital[PIN_BIN2] == HIGH);  // MOTOR_B_INVERT retained
  assert(digital[PIN_AIN1] == LOW && digital[PIN_AIN2] == HIGH);
  assert(digital[PIN_STBY] == HIGH);
  motor_output::stop();
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0 && digital[PIN_STBY] == LOW);

  motor_output::enable();
  assert(digital[PIN_STBY] == HIGH);

  motor_output::requestWheel(true, 140);
  assert(digital[PIN_BIN1] == LOW && digital[PIN_BIN2] == HIGH);  // left motor is inverted
  assert(pwm[PIN_PWMB] == 140);

  motor_output::requestWheel(true, -140);
  assert(digital[PIN_BIN1] == HIGH && digital[PIN_BIN2] == LOW);  // inverted reverse

  motor_output::requestWheel(false, 140);
  assert(digital[PIN_AIN1] == HIGH && digital[PIN_AIN2] == LOW);  // right motor is not inverted
  motor_output::requestWheel(false, -300);
  assert(digital[PIN_AIN1] == LOW && digital[PIN_AIN2] == HIGH);
  assert(pwm[PIN_PWMA] == 255);  // bounded output

  motor_output::stop();
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0);
  assert(digital[PIN_STBY] == LOW);

  motor_output::brake();
  assert(digital[PIN_STBY] == HIGH);
  assert(digital[PIN_AIN1] == HIGH && digital[PIN_AIN2] == HIGH && pwm[PIN_PWMA] == 255);
  assert(digital[PIN_BIN1] == HIGH && digital[PIN_BIN2] == HIGH && pwm[PIN_PWMB] == 255);

  motor_output::latchFault();
  assert(motor_output::faulted());
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0 && digital[PIN_STBY] == LOW);
  motor_output::request(200, -200);
  motor_output::requestWheel(true, 100);
  motor_output::enable();
  motor_output::brake();
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0 && digital[PIN_STBY] == LOW);
  motor_output::stop();
  motor_output::begin();
  assert(motor_output::faulted());
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0 && digital[PIN_STBY] == LOW);
  motor_output::clearFault();
  assert(!motor_output::faulted());
  assert(pwm[PIN_PWMA] == 0 && pwm[PIN_PWMB] == 0 && digital[PIN_STBY] == LOW);  // no auto-resume
  motor_output::request(100, 90);  // fresh command after explicit clear
  assert(pwm[PIN_PWMB] == 100 && pwm[PIN_PWMA] == 90 && digital[PIN_STBY] == HIGH);
}
