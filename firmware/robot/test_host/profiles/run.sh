#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$here/../../src"
build="$(mktemp -d)"
trap 'rm -f "$build/test_profiles"; rmdir "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
    -I"$source_dir" "$here/test_profiles.cpp" "$source_dir/profiles/ProfileState.cpp" \
    -o "$build/test_profiles"
"$build/test_profiles"
echo "Profile model tests passed"
