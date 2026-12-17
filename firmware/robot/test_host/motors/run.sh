#!/usr/bin/env bash
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"
R="$H/../../src"
BIN="$(mktemp /tmp/elxie-motor-output.XXXXXX)"
trap 'rm -f "$BIN"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -I"$H/../cards/stubs" -I"$R" \
  "$H/test_motor_output.cpp" "$R/hardware/MotorOutput.cpp" -o "$BIN"
"$BIN"
echo "Motor output host tests passed"
