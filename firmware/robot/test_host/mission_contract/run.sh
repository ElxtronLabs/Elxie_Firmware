#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
build="$(mktemp -d)"
trap 'rm -f "$build/test_ports"; rmdir "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer \
    -fsanitize=address,undefined -no-pie -I"$here/../../src/games/missions" \
    "$here/test_ports.cpp" -o "$build/test_ports"
"$build/test_ports"
echo "Mission port tests passed"
