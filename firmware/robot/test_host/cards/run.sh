#!/usr/bin/env bash
# PC tests for the card reader and Card Coding (no robot needed): g++ with Arduino stubs.
# Checks card decoding/debounce, the Card Coding flow, and that every card program passes the
# real Blocks validator. Run from anywhere: firmware/robot/test_host/cards/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../../src/blocks"; B="$H/build"; mkdir -p "$B"; cd "$B"
F="-std=gnu++17 -DARDUINO=10819 -I$H/stubs -I$R -I$R/vm -fsanitize=address,undefined -no-pie"
g++ $F "$H/test_program.cpp" "$R/card_program.cpp" "$R/vm/program.cpp" -o test_program && ./test_program
g++ $F "$H/test_reader.cpp" "$H/plat.cpp" "$R/card_reader.cpp" -o test_reader && ./test_reader | grep -v '^\[Cards\]'
g++ $F "$H/test_flow.cpp" "$R/card_coding.cpp" "$R/card_program.cpp" "$R/vm/program.cpp" -o test_flow && ./test_flow
M="$H/../../src/games/missions"
g++ $F "$H/test_bat_ears.cpp" "$R/bat_ears.cpp" "$M/MissionRunner.cpp" "$M"/adventure1/*.cpp "$M"/adventure2/*.cpp "$M"/adventure3/*.cpp "$M"/adventure4/*.cpp -o test_bat_ears && ./test_bat_ears | grep -v '^\[BatEars\]'
g++ $F "$H/test_road_runner.cpp" "$R/road_runner.cpp" "$R/road_follow.cpp" "$R/road_surface.cpp" "$M/MissionRunner.cpp" "$M"/adventure1/*.cpp "$M"/adventure2/*.cpp "$M"/adventure3/*.cpp "$M"/adventure4/*.cpp -o test_road_runner && ./test_road_runner | grep -v '^\[RoadRunner\]'
