#!/usr/bin/env bash
# PC tests for who owns control and which Free Ride requests are allowed (no robot needed).
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../../src"; B="$H/build"
mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$R/core" -I"$R/communication" "$H/test_control.cpp" -o test_control
./test_control
