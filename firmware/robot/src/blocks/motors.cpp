#include "motors.h"

#include <math.h>

#include "../config/BoardConfig.h"
#include "blocks_config.h"
#include "../hardware/MotorOutput.h"

// Keep Blocks speed mapping and per-wheel trim here; MotorOutput owns all TB6612 pins.
namespace motors {

static void drive(bool isLeft, float pct) {
  float mag = fabsf(pct);
  if (mag < 1.0f) {  // coast
    motor_output::writeWheel(isLeft, 0);
    return;
  }
  if (mag > 100.0f) mag = 100.0f;
  // Map 1..100 % onto MIN_DUTY..1.0 so low speeds still move the wheels.
  float frac = MOTOR_MIN_DUTY + (1.0f - MOTOR_MIN_DUTY) * (mag / 100.0f);
  // Per-wheel trim from BoardConfig.h (same values as the games and Free Ride)
  frac *= pct > 0 ? (isLeft ? MOTOR_TRIM_LEFT_FWD : MOTOR_TRIM_RIGHT_FWD)
                  : (isLeft ? MOTOR_TRIM_LEFT_REV : MOTOR_TRIM_RIGHT_REV);
  if (frac > 1.0f) frac = 1.0f;
  const int pwm = (int)(frac * 255.0f + 0.5f);
  motor_output::writeWheel(isLeft, pct > 0 ? pwm : -pwm);
}

void begin() {
  motor_output::begin();
}

void write(float leftPct, float rightPct) {
  motor_output::enable();
  drive(true, leftPct);
  drive(false, rightPct);
}

void release() {
  motor_output::stop();
}

void brake() { motor_output::brake(); }

}  // namespace motors
