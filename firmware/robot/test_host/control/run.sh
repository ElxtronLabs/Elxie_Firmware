#!/usr/bin/env bash
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"
BIN="$(mktemp /tmp/elxie-input-owner.XXXXXX)"
BIN2="$(mktemp /tmp/elxie-movement-owner.XXXXXX)"
trap 'rm -f "$BIN" "$BIN2"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -I"$H/../../src/core" \
  "$H/test_input_owner_policy.cpp" -o "$BIN"
"$BIN"
echo "Input owner policy tests passed"
g++ -std=c++17 -Wall -Wextra -Werror -I"$H/../../src/core" \
  "$H/test_movement_owner_policy.cpp" -o "$BIN2"
"$BIN2"
echo "Movement owner policy tests passed"
