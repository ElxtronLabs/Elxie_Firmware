#!/usr/bin/env bash
# PC tests for the Adventure 2 mission rules (no robot needed). Run from anywhere.
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../../src"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$R/games/missions" -I"$R/blocks" \
  "$H/test_adventure2.cpp" "$R/games/missions/adventure2.cpp" "$R/blocks/grid_step.cpp" -o test_adventure2
./test_adventure2
