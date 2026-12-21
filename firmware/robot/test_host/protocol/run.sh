#!/usr/bin/env bash
# PC tests for the product protocol engine (no robot needed): g++ with sanitizers, driven by the
# shared contract fixtures; then the frames it produced are validated by the contract checker.
# Needs ArduinoJson (installed by `pio run -d firmware/robot`). Run from anywhere.
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../.."; C="$R/src/communication"; B="$H/build"
J="$R/.pio/libdeps/esp32s3_dev/ArduinoJson/src"; K="$R/../../contracts"
[ -d "$J" ] || { echo "ArduinoJson not found: run 'pio run -d firmware/robot' once"; exit 2; }
mkdir -p "$B"; cd "$B"
g++ -std=gnu++17 -Wall -Wextra -fsanitize=address,undefined -I"$J" -I"$C" "$H/test_protocol.cpp" "$C/ProductProtocol.cpp" "$R/src/profiles/CompanionSync.cpp" -o test_protocol
./test_protocol "$K" "$B/emitted.json"
node "$K/tools/check-fixtures.mjs" --emitted "$B/emitted.json"
