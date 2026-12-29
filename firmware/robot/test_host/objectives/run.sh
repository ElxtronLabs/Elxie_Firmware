#!/usr/bin/env bash
# PC tests for the star objectives of 1.1-4.7 from play to sync: mission runner, durable profile store
# (in-memory banks) and companion sync together, with saves made by the earlier scoring rules.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../src"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie -I"$src" \
    "$here/test_objectives.cpp" "$src"/profiles/{ProfileState,MissionStore,CompanionSync}.cpp \
    "$src"/storage/{ProfileBanks,ProfilePrograms,ProfileRegistration}.cpp "$src/blocks/vm/program.cpp" \
    "$src/games/missions/MissionRunner.cpp" "$src"/games/missions/adventure1/*.cpp "$src"/games/missions/adventure2/*.cpp "$src"/games/missions/adventure3/*.cpp "$src"/games/missions/adventure4/*.cpp \
    -o "$build/test_objectives"
"$build/test_objectives"
