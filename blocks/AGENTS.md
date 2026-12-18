# AGENTS.md — rules for the Blocks subtree

You are working on **Elxie Block Code**, a block-coding platform (ages 5–12) for the Elxie robot (ESP32-S3).
Paths below are relative to `blocks/`. Read `docs/ARCHITECTURE.md` for design context, but note that its React/Vite/pnpm package layout describes a proposed architecture. The current editor is browser JavaScript in `apps/studio/`; the independent Next.js companion is `../../elxie-ui`. Read the relevant `spec/*.md` before touching code in that area.

## Product architecture

Follow the parent firmware AGENTS.md and the approved
ELXIE_CORE.md, ARCHITECTURE.md and PROTOCOLS.md in the
common workspace docs/ directory.

The Blocks architecture described in local documentation
must not override the approved system architecture.

Prioritize Milestone 1 requirements. Preserve existing
Blocks functionality without expanding unrelated features.

## The contract comes first
- `spec/opcodes.json` is the single source of truth for opcodes, syscalls, events, enums, limits and error codes.
- **Never hand-edit** generated opcode files. Edit the JSON and run `python3 tools/gen_opcodes.py`: it updates the canonical C++ header, protocol TypeScript constants, studio JS constants and the integrated robot header in `../firmware/robot/src/blocks/vm/` when present. Use `--check` for verification without writes.
- Sync shared editor artifacts explicitly with `node ../tools/sync-blocks-editor.mjs` (default sibling UI) or `--ui-dir /path/to/elxie-ui`. Use `--check` to detect drift. This preserves the UI-specific HTML, CSS, app and link files. Review changes separately in each repository; do not commit or push unless requested.
- Never renumber an existing id. Only append. A behavior change to an existing opcode/syscall needs a `bytecode_version` bump and a note in `spec/02-bytecode.md`.
- `tools/elxasm.py` is the reference compiler backend; `tools/elxie_cli.py` is the reference protocol client. The browser assembler/compiler must match them byte-for-byte.

## Always run before you say "done"
- `npm ci` installs pinned test-only DOM support (Node 20.19+); compiler tests load the vendored Blockly files. No pnpm workspace is present.
- `npm test` — VM golden traces + validator, JS/Python assembler parity, headless compiler tests and ESP-IDF stub compilation, including `../firmware/testbench/robot/main`.
- `python3 tools/gen_opcodes.py --check` and `node ../tools/sync-blocks-editor.mjs --check` — generated artifact and sibling UI consistency.
- On a machine with ESP-IDF, also `cd firmware && idf.py build` for the legacy standalone firmware. Do not flash hardware as part of routine verification.
If you change VM behavior on purpose: `tests/run_tests.sh --update`, then show the trace diff in your summary.

## Boundaries
- `firmware/components/elx_vm/` stays **portable C++17**: no ESP-IDF, no FreeRTOS, no heap allocation. It is compiled for the robot, the PC tests and WebAssembly.
- Legacy standalone hardware constants live in `firmware/main/board_config.h`; integrated robot configuration lives in `../firmware/robot/src/blocks/blocks_config.h`. Do not change pins without confirmed hardware requirements.
- Shared editor/compiler code is owned here and copied to the companion by the sync tool. Keep UI-specific bridge code in the UI repository.
- The compiler must follow every rule in `spec/02-bytecode.md` → "Compiler rules" (END per script, argument order, PUSH sizing, source map, stack-depth check).
- Reuse the existing VM for physical card programs,
  miniature IF/THEN rules and full block programs wherever
  practical.
- Program Manager owns execution authorization, profile
  isolation, persistence and progression restrictions.
- VM hardware operations must use shared hardware services
  and the centralized safety supervisor.
- Uploading a program must not automatically execute it.
- Enforce programming unlocks on the robot, not only in
  the companion application.

## Code style
- Preserve the existing browser JavaScript architecture; do not introduce React, Zustand or a package migration for routine fixes. Keep generated TypeScript constants compatible with strict TypeScript.
- C++: no exceptions, no RTTI, fixed-size buffers, `constexpr` over macros where possible (except `board_config.h`).
- Small files, one responsibility each. Name things after the spec (`drive_timed`, `TRACE_DATA`).

## Product rules (it's for children)
- Every user-facing string goes through i18n and is written for an 8-year-old: short, friendly, says what to do next.
- Touch targets ≥ 44 px. Run and Stop are always one tap. Never lose a child's work (autosave).
- Safety features in firmware (cliff guard, e-stop, speed cap, validator) must never be made optional for programs.

## When unsure
Ask in the plan instead of guessing, especially about hardware pins, protocol changes, or anything that changes what an existing block does.
