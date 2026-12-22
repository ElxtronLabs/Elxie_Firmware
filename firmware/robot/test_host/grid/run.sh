#!/usr/bin/env bash
# PC tests for the grid mat step (no robot needed): a simulated ELXIE drives over the mat.
# Run from anywhere: firmware/robot/test_host/grid/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/blocks"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_grid.cpp" "$S/grid_step.cpp" -o test_grid
./test_grid
