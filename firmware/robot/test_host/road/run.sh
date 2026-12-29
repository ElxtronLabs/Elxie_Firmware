#!/usr/bin/env bash
# PC tests for road following with corners and junctions: a simulated ELXIE drives over taped roads.
# Run from anywhere: firmware/robot/test_host/road/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/blocks"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_road.cpp" "$S/road_follow.cpp" -o test_road
./test_road
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_surface.cpp" "$S/road_surface.cpp" -o test_surface
./test_surface
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_push.cpp" -o test_push
./test_push
