#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../src"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
    -I"$src" "$here/test_companion_sync.cpp" "$src/profiles/CompanionSync.cpp" -o "$build/test_companion_sync"
"$build/test_companion_sync"
