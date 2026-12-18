#!/usr/bin/env bash
# PC tests for the motion gate (no robot needed): g++ with sanitizers.
# Run from anywhere: firmware/robot/test_host/motion/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/core"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_gate.cpp" "$S/MotionGate.cpp" -o test_gate
./test_gate
