#!/usr/bin/env bash
# PC tests for the companion profile link service (profile.beginLink / profile.link logic).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$here/../../src"
build="$(mktemp -d)"
trap 'rm -f "$build/test_link"; rmdir "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
    -I"$source_dir" "$here/test_link.cpp" "$source_dir/profiles/ProfileLinkService.cpp" \
    -o "$build/test_link"
"$build/test_link"
echo "Profile link service tests passed"
