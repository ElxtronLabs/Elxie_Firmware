# ELXIE Firmware

**ELXIE** is Elxtron Labs' smart educational toy robot for children aged 5–12. This repository contains the robot and remote firmware, Elxie Blocks platform, hardware testbenches, factory tools and technical documentation.

> The robot runs the play; the app keeps the record.

The companion application is developed independently in `elxie-ui`. Physical gameplay, progress, petting and saved program execution are intended to work on the robot without an app or internet connection after initial setup.

## Repository structure

```text
elxie-firmware/
├── firmware/
│   ├── robot/          # ESP32-S3, PlatformIO, Arduino core 2.0.17 (baseline)
│   ├── remote/         # ESP8266 D1 Mini, PlatformIO
│   └── testbench/
│       ├── robot/      # ESP-IDF hardware testbench
│       └── remote/     # PlatformIO hardware testbench
├── blocks/             # Language spec, Blockly editor, compiler, VM tests and tools
├── tools/
│   ├── factory/        # Build, flash, pair, calibrate and test utilities
│   └── dashboards/     # Web Serial testbench dashboards
└── docs/               # Hardware, firmware, Blocks and communication documentation
```

This is the intended extraction layout. The existing firmware implementation is the starting baseline, not the completed new architecture. Canonical contracts live in `contracts/` (Free Ride product contract 0.1.0; see `contracts/README.md`).

## Getting started

Use Ubuntu 22.04 with Git, Python 3, VS Code and PlatformIO. Install PlatformIO Core or the VS Code PlatformIO extension. Use the existing project configuration to resolve the pinned firmware dependencies.

From the repository root:

```bash
# Build robot firmware
pio run -d firmware/robot

# Build remote firmware
pio run -d firmware/remote
```

Host tests need no robot (g++ with sanitizers; `pio run -d firmware/robot` once first, it installs ArduinoJson for the protocol test):

```bash
bash firmware/robot/test_host/cards/run.sh      # card reader and Card Coding
bash firmware/robot/test_host/motion/run.sh     # motion gate
bash firmware/robot/test_host/grid/run.sh       # grid mat step (simulated mat)
bash firmware/robot/test_host/transport/run.sh  # BLE framing queues
bash firmware/robot/test_host/missions/run.sh   # mission engine and Adventure 1
bash firmware/robot/test_host/control/run.sh    # who owns control, Free Ride allow/deny rules
bash firmware/robot/test_host/protocol/run.sh   # product protocol engine, driven by the contract fixtures
node contracts/tools/check-fixtures.mjs         # contract fixtures against the registry
```

Before uploading, confirm the board, environment and serial port. Keep the robot stationary with wheels clear of the floor during initial bench testing.

```bash
# Upload robot firmware
pio run -d firmware/robot -t upload

# Upload remote firmware
pio run -d firmware/remote -t upload
```

The inherited factory `.bat` utilities are Windows-specific; their Ubuntu equivalents and independent build/flash behaviour must be verified during repository preparation.

## Technical references

| Area | Existing reference |
|---|---|
| Factory setup and calibration | `tools/factory/README.md` |
| Hardware wiring | `docs/hardware/PINOUT.md` |
| Blocks platform | `blocks/README.md`, `docs/blocks/BLOCKS_README.md` |
| Product BLE contract (current) | `contracts/README.md`, `contracts/product/FREE_RIDE.md` |
| Legacy BLE contract (being replaced) | `docs/app/Communication_JSON_Contract.md` |
| Existing documentation index | `docs/README.md` |

Preserve these references during extraction. Legacy documentation may describe the previous monorepo layout and must not override approved requirements or architecture.

The new development documentation comprises `ELXIE_CORE.md`, `SYSTEM_AUDIT.md`, `ARCHITECTURE.md`, `PROTOCOLS.md` and, when prepared, `IMPLEMENTATION_PLAN.md`, `AGENTS.md` and `CLAUDE.md`.

## Development principles

- Keep robot and remote firmware in this repository; develop the companion app separately.
- The robot owns physical gameplay, progression, pet state, program execution and movement authorization.
- Reuse existing drivers and the Blocks VM; refactor incrementally after baseline verification.
- Route all movement through shared motion and safety services as the approved architecture is implemented. Never bypass motor safety in development builds.
- Firmware owns versioned device contracts and Blocks artifacts; coordinate compatible changes with `elxie-ui` and validate shared fixtures.
- Keep `blocks/spec/opcodes.json` canonical. Do not renumber existing opcodes. The inherited generator is `python3 blocks/tools/gen_opcodes.py`; verify generated artifact paths and replace old app-copy workflows with versioned distribution.
- Keep `main` buildable. Use short-lived branches, reviewed pull requests and relevant tests. Never commit secrets, device credentials, build caches or factory logs.

## Source baseline and history

This independent repository is intended to start with a fresh Git history using the firmware implementation extracted from the following monorepo snapshot:

| Item | Reference |
|---|---|
| Original repository | [ElxtronLabs/elxie](https://github.com/ElxtronLabs/elxie) |
| Source commit | [`d42773dddd27087c18dad6e7c3cf5e860c24645a`](https://github.com/ElxtronLabs/elxie/commit/d42773dddd27087c18dad6e7c3cf5e860c24645a) |
| Extraction scope | Robot, remote, testbenches, Blocks, relevant tools and documentation |
| Excluded | Previous companion application, unrelated UI deployment files, local secrets and build outputs |

Historical commits remain accessible in the original repository rather than being imported into this repository. Record any deliberately retained local changes or migration-specific adjustments when establishing the initial commit. The baseline must be checked against the source snapshot and built independently before feature development begins.

## Current milestone

Establish a reproducible baseline, then implement the approved robot-first architecture and the first end-to-end offline mission experience. Milestone 1 covers core functionality and Adventures 1–2 (10 missions, up to 30 stars). Later adventures and full Blockly access follow in subsequent phases.
