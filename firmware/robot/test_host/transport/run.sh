#!/usr/bin/env bash
# PC tests for the BLE framing queues (no robot needed): g++ with sanitizers.
# Run from anywhere: firmware/robot/test_host/transport/run.sh
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../../src/communication"; B="$H/build"; mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/test_frames.cpp" "$S/FrameQueue.cpp" -o test_frames
./test_frames
