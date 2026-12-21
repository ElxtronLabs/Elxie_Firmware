# ELXIE firmware — agent instructions

Read `../AGENTS.md` when working in the parent workspace; in a standalone checkout, follow the same rules using local paths.

## Subsystem map (start here instead of broad scans)

- Robot ESP32-S3 source: `firmware/robot/src/{communication,core,fixture,games,hardware,profiles,storage}/`
- Blocks runtime (guarded): `firmware/robot/src/blocks/` and `blocks/`
- Remote ESP8266: `firmware/remote/src/`
- Contracts & tools: `contracts/product/messages.json`, `contracts/fixtures/`, `contracts/tools/`
- Docs (load only when needed): `docs/product/{ARCHITECTURE.md,ELXIE_CORE.md,PROTOCOLS.md}`, `docs/hardware/PINOUT.md`, `docs/firmware/{DEBUGGING.md,MISSION_ENGINE.md}`
- Legacy/quarantined: `firmware/robot/legacy/sketch_elxie_firmware_legacy.cpp` (do not refactor without explicit approval)

## Boundaries & safety

- Separate transport (`communication/`), orchestration/safety (`core/`), hardware (`hardware/`), games (`games/`), profiles (`profiles/`), and storage (`storage/`).
- Keep `config/BoardConfig.h` pin mappings and safety timeouts intact. Never format-on-failure or auto-resume interrupted motion.
- Keep VM opcode IDs and `spec/opcodes.json` / `packages/protocol/src/opcodes.gen.ts` aligned.

## Verification (from `elxie-firmware/`)

Run only the checks relevant to your diff (full suite before integration):

```sh
~/.platformio/penv/bin/pio run -d firmware/robot
~/.platformio/penv/bin/pio run -d firmware/remote
bash firmware/robot/test_host/cards/run.sh
bash firmware/robot/test_host/motion/run.sh
bash firmware/robot/test_host/transport/run.sh
bash firmware/robot/test_host/control/run.sh
bash firmware/robot/test_host/missions/run.sh
bash firmware/robot/test_host/protocol/run.sh
node contracts/tools/check-fixtures.mjs
(cd blocks && npm test)
python3 tests/tools/gen_opcodes.py --check
node tools/sync-blocks-editor.mjs --check
```
