#!/usr/bin/env bash
# PC tests for the mission engine and Mission 1.1 (no robot, no storage needed): g++ with sanitizers.
# Run from anywhere: firmware/robot/test_host/missions/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/games/missions"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_missions.cpp" \
    "$S/MissionRunner.cpp" "$S/Mission11ZoomZoom.cpp" "$S/Mission12GoStop.cpp" "$S/Mission13Park.cpp" "$S/Mission14Delivery.cpp" -o test_missions
./test_missions
