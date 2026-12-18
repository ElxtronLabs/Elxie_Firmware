#!/usr/bin/env bash
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"
R="$(cd "$H/../../src" && pwd)"
BIN="$(mktemp /tmp/elxie-motor-output.XXXXXX)"
trap 'rm -f "$BIN"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -I"$H/../cards/stubs" -I"$R" \
  "$H/test_motor_output.cpp" "$R/hardware/MotorOutput.cpp" -o "$BIN"
"$BIN"
if rg -n 'digitalWrite\s*\(\s*PIN_(STBY|AIN1|AIN2|BIN1|BIN2|MOTOR_STBY)|analogWrite\s*\(\s*PIN_(PWMA|PWMB|MOTOR_L_PWM|MOTOR_R_PWM)' \
  "$R" | rg -v '/hardware/MotorOutput.cpp:'; then
  echo "Motor pin/PWM access must stay in hardware/MotorOutput.cpp" >&2
  exit 1
fi
echo "Motor output host tests passed"
