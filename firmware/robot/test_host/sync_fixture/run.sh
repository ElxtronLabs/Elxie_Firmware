#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../src"
json="$here/../../.pio/libdeps/esp32s3_dev/ArduinoJson/src"
test -d "$json" || { echo "Run the normal robot PlatformIO build to install ArduinoJson first."; exit 2; }
build="$(mktemp -d)"
trap 'rm -f "$build/test" "$build/bank0.bin" "$build/bank1.bin"; rmdir "$build"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie \
    -DELXIE_SYNC_FIXTURE=1 -I"$src" -I"$json" "$here/test_fixture.cpp" \
    "$src"/fixture/{FixtureData,FixtureSync}.cpp \
    "$src"/communication/{ProductProtocol,FrameQueue}.cpp \
    "$src"/profiles/{MissionStore,ProfileState,OfflineSyncSession}.cpp \
    "$src"/storage/{ProfileBanks,ProfileBankFiles,ProfilePrograms,ProfileRegistration}.cpp \
    "$src/blocks/vm/program.cpp" -o "$build/test"
"$build/test" "$build"
echo "Bluetooth fixture protocol tests passed"
