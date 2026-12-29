#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$here/../../src"
build="$(mktemp -d)"
trap 'rm -f "$build/test_banks" "$build/bank0.bin" "$build/bank1.bin" "$build"/p*.elxb; rmdir "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie \
    -I"$source_dir" "$here/test_banks.cpp" "$source_dir/profiles/ProfileState.cpp" \
    "$source_dir/profiles/OfflineSyncSession.cpp" "$source_dir/profiles/MissionStore.cpp" "$source_dir/storage/ProfileBanks.cpp" "$source_dir/storage/ProfileBankFiles.cpp" \
    "$source_dir/games/missions/MissionRunner.cpp" "$source_dir"/games/missions/adventure1/*.cpp "$source_dir"/games/missions/adventure2/*.cpp "$source_dir"/games/missions/adventure3/*.cpp "$source_dir"/games/missions/adventure4/*.cpp \
    "$source_dir/storage/ProfilePrograms.cpp" "$source_dir/storage/ProfileRegistration.cpp" "$source_dir/blocks/vm/program.cpp" \
    -o "$build/test_banks"
"$build/test_banks" "$build"
echo "Profile storage tests passed"
