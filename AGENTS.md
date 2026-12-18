# ELXIE firmware — agent instructions

Read shared workspace `../AGENTS.md` and relevant `../docs/` planning documents explicitly if not loaded automatically. In standalone checkout use the synchronized approved copies in `docs/`; if missing, request them. Nested instructions supplement, not override, approved architecture.

## Boundaries
- `firmware/robot`: ESP32-S3 Arduino/PlatformIO; `firmware/remote`: ESP8266; `firmware/testbench`: hardware tests; `blocks`: canonical language/VM/tooling; `tools`: factory and synchronization utilities. The Blocks subtree and integrated runtime at `firmware/robot/src/blocks/` are maintained by a separate developer. Inspect actual paths before edits.
- User work is focused on firmware behavior and game mission logic. Prefer firmware-owned hardware, core, orchestration, and game/domain modules. Keep changes to `blocks/` and `firmware/robot/src/blocks/` minimal; do not refactor Blocks internals, modify its VM/compiler/editor or generated artifacts, or change its product behavior without coordination with its maintainer.
- If a task depends on a Blocks-owned change, define the smallest required interface and coordinate it with the Blocks maintainer first. Prefer firmware-side adapters, tests/fixtures, or proposals when possible. Mission rules and robot-side evaluation belong to the firmware/game owner; Blocks-specific implementation is coordinated with the maintainer.
- Separate transport, orchestration, domain, services and HAL. One authoritative driver per peripheral; all actuation including VM/legacy routes through safety gate. No blocking control loop, unbounded queue or callback-owned mutable gameplay state. Centralize pins, calibration, timing and limits.
- Remote supplies input/status; robot authorizes. Stop, revoke and require fresh input on loss/takeover/profile switch; never resume interrupted motion automatically. Preserve old data on failed writes; persist mission results before success events. No format-on-failure.
- Keep VM opcode IDs stable; use canonical generated artifacts and fixtures. Contract edits require F/U/G review and versioning before integration. Preserve testbench/factory tools.

## Verification (from firmware root)
Use installed PlatformIO (`~/.platformio/penv/bin/pio` if not on PATH). Run checks relevant to the changed firmware paths. The robot build compiles the integrated Blocks runtime; do not run Blocks-owned package, generator, editor-sync, or dependency workflows unless a coordinated Blocks change requires them. The Blocks maintainer owns those checks. Run the robot and remote firmware builds as relevant:
```sh
pio run -d firmware/robot
pio run -d firmware/remote
```

Run `bash firmware/robot/test_host/cards/run.sh` when a change affects card or integrated Blocks motion paths. Blocks-maintained checks belong to B and require coordination:

```sh
(cd blocks && npm test)
python3 blocks/tools/gen_opcodes.py --check
node tools/sync-blocks-editor.mjs --check
```

Blocks dependencies: `(cd blocks && npm ci --ignore-scripts --no-audit --no-fund)` is owned by B and should run only for a coordinated Blocks task. Editor sync supports `--ui-dir`; coordinate writes with the UI owner. Verify script options before modifying generated files. Keep host tests deterministic and sanitizer-compatible. Do not flash or operate motors without explicit authorization and safe supervised setup. Report actual hardware timing separately from host results.
