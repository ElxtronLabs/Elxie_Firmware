#!/usr/bin/env bash
# PC tests for road following with corners and junctions: a simulated ELXIE drives over taped roads.
# Run from anywhere: firmware/robot/test_host/road/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/blocks"; B="$H/build"; mkdir -p "$B"; cd "$B"
one() {  # name, sources: built and run, its output kept together
  local n=$1; shift
  { g++ -O2 -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/$n.cpp" "$@" -o "$n" && "./$n"; } > "$n.log" 2>&1
}
one test_road "$S/road_follow.cpp" & a=$!
one test_surface "$S/road_surface.cpp" & b=$!
one test_gyro_zero & c=$!
bad=0
wait $a || bad=1
wait $b || bad=1
wait $c || bad=1
cat test_road.log test_surface.log test_gyro_zero.log
exit $bad
