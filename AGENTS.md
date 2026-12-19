# ELXIE firmware — agent instructions

Read shared workspace `../AGENTS.md` and relevant `../docs/` planning documents explicitly if not loaded automatically. In standalone checkout use the synchronized approved copies in `docs/`; if missing, request them. Nested instructions supplement, not override, approved architecture.

## Boundaries
- `firmware/robot`: ESP32-S3 Arduino/PlatformIO; `firmware/remote`: ESP8266; `firmware/testbench`: hardware tests; `blocks`: canonical language/VM/tooling; `tools`: factory and synchronization utilities. Inspect actual paths before edits.
- Separate transport, orchestration, domain, services and HAL. One authoritative driver per peripheral; all actuation including VM/legacy routes through safety gate. No blocking control loop, unbounded queue or callback-owned mutable gameplay state. Centralize pins, calibration, timing and limits.
- Remote supplies input/status; robot authorizes. Stop, revoke and require fresh input on loss/takeover/profile switch; never resume interrupted motion automatically. Preserve old data on failed writes; persist mission results before success events. No format-on-failure.
- Keep VM opcode IDs stable; use canonical generated artifacts and fixtures. Contract edits require F/U/G review and versioning before integration. Preserve testbench/factory tools.

## Verification (from firmware root)
Use installed PlatformIO (`~/.platformio/penv/bin/pio` if not on PATH). Run relevant checks; full baseline before integration:
```sh
pio run -d firmware/robot
pio run -d firmware/remote
bash firmware/robot/test_host/cards/run.sh
bash firmware/robot/test_host/motion/run.sh
bash firmware/robot/test_host/transport/run.sh
bash firmware/robot/test_host/control/run.sh
bash firmware/robot/test_host/missions/run.sh
bash firmware/robot/test_host/protocol/run.sh   # needs ArduinoJson: run `pio run -d firmware/robot` once first
node contracts/tools/check-fixtures.mjs
(cd blocks && npm test)
python3 blocks/tools/gen_opcodes.py --check
node tools/sync-blocks-editor.mjs --check
```
Blocks dependencies: `(cd blocks && npm ci --ignore-scripts --no-audit --no-fund)` when needed and authorized. Editor sync supports `--ui-dir` for alternate checkout; coordinate writes with UI owner. Verify current script options before modifying generated files. Keep host tests deterministic and sanitizer-compatible. Do not flash or operate motors without explicit authorization and safe supervised setup. Report actual hardware timing separately from host results.
