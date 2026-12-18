#include "motors.h"

#include <math.h>

#include "../config/BoardConfig.h"
#include "blocks_config.h"
#include "../hardware/MotorOutput.h"

// Keep Blocks speed mapping and per-wheel trim here; MotorOutput owns all TB6612 pins.
namespace motors {

void begin() {
  motor_output::begin();
}

void write(float leftPct, float rightPct) {
  // Apply both wheels together through the gate; do not let a one-wheel update expose
  // the partially updated pair to the driver.
  float pct[2] = {leftPct, rightPct};
  int pwm[2] = {0, 0};
  for (int wheel = 0; wheel < 2; ++wheel) {
    const bool isLeft = wheel == 0;
    float mag = fabsf(pct[wheel]);
    if (mag < 1.0f) continue;
    if (mag > 100.0f) mag = 100.0f;
    float frac = MOTOR_MIN_DUTY + (1.0f - MOTOR_MIN_DUTY) * (mag / 100.0f);
    frac *= pct[wheel] > 0 ? (isLeft ? MOTOR_TRIM_LEFT_FWD : MOTOR_TRIM_RIGHT_FWD)
                            : (isLeft ? MOTOR_TRIM_LEFT_REV : MOTOR_TRIM_RIGHT_REV);
    if (frac > 1.0f) frac = 1.0f;
    const int value = (int)(frac * 255.0f + 0.5f);
    pwm[wheel] = pct[wheel] > 0 ? value : -value;
  }
  motor_output::request(pwm[0], pwm[1]);
}

void release() {
  motor_output::stop();
}

void brake() { motor_output::brake(); }

}  // namespace motors
