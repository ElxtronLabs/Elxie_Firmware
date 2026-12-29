#!/usr/bin/env bash
# PC tests for the mission engine and Adventure 1 (no robot, no storage needed): g++ with sanitizers.
# Run from anywhere: firmware/robot/test_host/missions/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/games/missions"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -no-pie -I"$S" "$H/test_engine.cpp" "$H/test_adventure1.cpp" "$H/test_adventure2.cpp" "$H/test_adventure3.cpp" "$H/test_adventure4.cpp" \
    "$S/MissionRunner.cpp" "$S/adventure1/Adventure1.cpp" "$S/adventure1/Mission11ZoomZoom.cpp" "$S/adventure1/Mission12GoStop.cpp" "$S/adventure1/Mission13Park.cpp" "$S/adventure1/Mission14Delivery.cpp" \
    "$S/adventure2/Adventure2.cpp" "$S/adventure2/Mission2xCardMagic.cpp" "$S/adventure2/Adventure2Rules.cpp" \
    "$S/adventure3/Adventure3.cpp" "$S/adventure3/SightTracker.cpp" "$S/adventure3/Mission31Peekaboo.cpp" "$S/adventure3/Mission32Freeze.cpp" "$S/adventure3/Mission3xRules.cpp" \
    "$S/adventure4/Adventure4.cpp" "$S/adventure4/Mission4xRoad.cpp" -o test_missions
./test_missions
