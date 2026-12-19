# Two-developer guide to profiles, storage and game modes

**First milestone** — Child A finishes Zoom Zoom offline, the robot remembers the result after reboot, and child B can play without inheriting A's progress. Repeat in reverse. Use the [architecture and storage budget](GAME_MODES_AND_PROFILES.md) for design details.

Developer A owns profiles, card registration and persistence. Developer B owns missions, scoring and robot activity integration. Start independent model and recovery work now using the [profile storage baseline](PROFILE_STORAGE_BASELINE.md). Complete the shared setup before integrating the ports. Each numbered step is a suggested reviewable change. Paths under `src/` and `test_host/` are relative to [firmware/robot](../../firmware/robot/). New paths and interface names are proposals.

## 0. Agree on shared interfaces

1. Pick the same clean base commit. Record the robot build and existing host test results using the checks at the end of this guide. Keep unrelated local changes out of the branches.
2. B shares the [mission proposal](MISSION_ENGINE.md), `src/games/missions/Ports.h`, `Progression.h`, fakes and traces. Compare those files with the [draft header](../../firmware/robot/src/games/missions/Ports.h) and run the existing portable C++17 test under `test_host/mission_contract/`. Keep one agreed header. Agree on bounded types before implementing the adapters. Keep this change independent of Arduino, BLE, FFat and the VM.
3. Agree on fixtures for two linked children A (Maya) and B (Arun) with different stable IDs, zero stars, Adventure 1 open and A active. Include an unlinked device, a locked Adventure 2 mission and a failed write. Use symbolic card patterns until the physical map is approved.
4. From that shared commit, A creates `feat/profile-storage` and B creates `feat/mission-engine` in separate checkouts. Each owns their tests. Have the other developer review shared header or fixture changes first and bring that change into both branches before using it.

| Shared operation | Developer A provides | Developer B uses |
|---|---|---|
| `ProfilePort::active()` | RAM snapshot of validity, robot ID, generation and profile ID | Check identity on each step |
| `ProfilePort::allocateAttemptId()` | Reboot-safe ID or zero on failure | Bind the ID to the immutable attempt key |
| `ProgressPort::read()` | Consistent progress revision and 22 best-star values | Check eligibility through shared progression rules |
| `ProgressPort::commit()` | Apply once per key. Return the status of the existing transaction on repeats | Stop and submit. Repeat the same candidate while pending. Celebrate once after confirmed success |
| Greeting ready | Provide the committed profile ID, display name and operation ID on registration or card switch | Show the greeting once before the menu. Drop stale or duplicate events |
| Switch or cancel | Signal a pending switch, resolve submitted writes and persist the selection after stop acknowledgement | Stop, revoke, discard stale inputs and acknowledge cancellation before A changes the active child |

Agree how profile updates invalidate old snapshots. On a revision conflict, reload and revalidate the original attempt. Never reassign it to the current child. These operations are internal. Version and review any shared product protocol changes with firmware, UI and game owners before integration.

## 1. Developer A — profiles, card registration and storage

**Start with A1 while B starts B1.** Own `src/profiles/`, `src/storage/`, [Blocks storage](../../firmware/robot/src/blocks/storage.cpp), the shared card routing adapter and `test_host/{profiles,storage}/`. Use a simulated controller that acknowledges stop until B connects the real one.

1. **A1 — Build the profile model.** Define two optional bindings, stable child IDs, bounded app-registered display names, last active ID, generation and revision. Give each child separate mission records, unlocks, rewards, pet score and program index. Implement the shared operations against RAM. Test duplicate bindings, third-child rejection, same numbered program slot for both children and isolation after switching.
2. **A2 — Make mounting safe.** Inventory all callers of Blocks storage. Give one service responsibility for FFat. Disable automatic formatting on mount failure and remove delete-before-replace writes. Distinguish verified blank provisioning, valid legacy data and recovery. Preserve pairing, calibration and unassigned legacy programs. Test mount failure without erasing files.
3. **A3 — Implement recovery before saving real profiles.** Build a host file adapter with injected failures. Encode version, generation, sequence, length, checksum and commit marker. Follow the [two-bank write procedure](GAME_MODES_AND_PROFILES.md#durable-writes-and-recovery). Interrupt every write stage and reopen the store. Require a consistent committed state or explicit recovery. Test incompatible versions and full storage.
4. **A4 — Implement durable attempts.** Reserve unique attempt IDs across reboot. Serialize bounded write requests outside the control loop. Validate identity, revision and award limits. Commit the mission best, unlocks, rewards, related pet updates and journal entry together. Return success only after readback. Repeat a request after a lost reply and prove it applies once. Deliver the host adapter to B at checkpoint 1.
5. **A5 — Isolate programs and pet data.** Scope list, load, save and delete by generation and child. Validate replacement copies before switching references. Enforce quotas for both profiles. Checkpoint eligible pet changes at the agreed interval and on switch. Save different programs to slot 0 for A and B, reboot and compare bytes. Fail an overwrite and verify both prior programs remain usable.
6. **A6 — Add registration.** Reuse the [existing reader](../../firmware/robot/src/blocks/card_reader.cpp) and agree the pattern map with B. Route one event per insertion. Require an authorized parent, empty slot, physical profile card and durable association. Agree the name field and OLED character support with B and the app team. Commit the name with the binding and signal one greeting for the registered child, including the second slot. Persist a pending link ID and reconcile interrupted confirmation. Test an unknown card, duplicated pattern, interrupted link and replacement. Use a fake parent service only in tests until claim and backend authorization are ready.
7. **A7 — Add switching and boot restore.** Request a stop from B's controller. Wait for acknowledgement, settle A's submitted result, validate B, then commit A's checkpoint and B's active ID together. Clear old caches. Send B the newly selected child’s saved name only after successful commit, including offline. Test an authorized rename followed by reboot. Restore only a valid linked child at boot. Test failed switches and reset at each boundary. A mismatched app selection must prompt for the matching physical card.
8. **A8 — Complete offline sync.** Expose revisioned changes and a consistent snapshot on journal rollover. Retain pending deletions, reject stale generations and separate local receipt from cloud acknowledgement. Test retry, reset, unlink and slot reuse. Coordinate real account and backend tests with the UI owner.

**A is ready for integration when** the shared tests pass against the durable adapter, the same result survives a reopened store exactly once, and switching never changes the other child's data. Hand B the adapter, test commands, supported failure cases and any outstanding hardware measurements.

## 2. Developer B — game modes and mission integration

**Start with B1 while A starts A1.** Own `src/games/missions/`, [GameManager](../../firmware/robot/src/games/GameManager.cpp), [RobotController](../../firmware/robot/src/core/RobotController.cpp), menu integration and `test_host/missions/`. Keep the temporary profile implementation under host tests so it cannot enable a production guest mode.

1. **B1 — Build the runner.** Implement a small test double for the shared operations, a virtual clock, scripted sensor observations and a recording output adapter. Let tests delay, reject or duplicate a save reply. Start with A active. Prove that switching fixtures changes eligibility and that an unlinked device cannot start.
2. **B2 — Implement the mission lifecycle.** Model idle, preparing, running, evaluating, saving, completed and cancelled. Add a recoverable save-error path. Each tick consumes bounded events and returns feedback or authorized action requests. Check readiness, safety, unlocks and attempt identity before play. Unit-test cancellation in every phase.
3. **B3 — Implement 1.1 Zoom Zoom.** Track accepted forward, backward, left, right and stop observations. Test missing directions, refused commands, stale observations and the spin bonus separately. Agree measurement thresholds and scoring rules before enabling physical awards. Keep feedback timings configurable and nonblocking.
4. **B4 — Implement progression.** Derive the proposed best from the active snapshot and approved evidence. Cap each mission at three stars, retain higher previous scores and unlock the next adventure only on its checkride. Repeat the same candidate while pending and wait for confirmed success before celebrating. Test delayed replies, failed saves, repeated completion and lower-scoring replay. Deliver the trace suite at checkpoint 1.
5. **B5 — Connect the robot lifecycle.** Implement the [personalized OLED greeting](GAME_MODES_AND_PROFILES.md#personalized-oled-greeting) through LocalMenu and the face engine. Test display order and expiry with a fake clock, including rapid switches, long names and safety alerts. Adapt existing start, update, input and abort paths to the runner. Keep curriculum IDs separate from legacy game IDs. Start 1.1 from the robot menu. Route all motion through the existing owner and safety gate. Test stop, takeover, dependent input loss, unsafe sensors and profile switching. Revoke ownership, clear queued input and require fresh control after interruption.
6. **B6 — Replace the test double in integration.** Inject A's adapter at the controller boundary. Run the unchanged traces against it. While a write is pending, stop immediately on a switch request and wait for the original outcome to resolve. Ignore stale feedback for the newly selected child. Complete checkpoint 2 before expanding production modes.
7. **B7 — Finish Adventure 1.** Implement 1.2 Go & Stop, 1.3 Park in the Garage and 1.4 Special Delivery in order. For each, write positive, retry, cancellation and invalid-sensor tests before wiring hardware. Verify the checkride unlocks Adventure 2 and Feed Me for the earning child only.
8. **B8 — Finish Adventure 2.** Consume A's routed instruction events. Add five-instruction editing, Go, Oops and Clear. Use the canonical program manager and VM path with profile checks. Test grid estimates and turns before integrating 2.1–2.6 in order. Follow the [mission test backlog](GAME_MODES_AND_PROFILES.md#mission-test-backlog). Keep the optional 2.6 editor constrained and separate from offline completion.

**B is ready for integration when** the same runner passes with delayed or failed saves, never awards a rejected movement and cannot restart interrupted motion. Hand A the traces, expected progress changes and stop acknowledgement behavior.

## 3. Join the branches at three checkpoints

| Checkpoint | When | Joint procedure and pass condition |
|---|---|---|
| 1. Host integration | A4 and B4 | B creates a temporary integration branch from the shared base and merges both reviewed branches. A connects the durable host adapter to B's test runner. B runs the same trace suite against both stores without robot wiring. Compare committed records and emitted events. Fix discrepancies on the owning branch. |
| 2. Robot and two children | A7 and B6, with authorized setup available | A supplies linked profiles and B connects the controller. Complete the offline sequence below on supervised hardware. Verify storage, safety and correct attribution before expanding production missions. |
| 3. Full regression | A8 and B8 | Run all ten missions, repeat cross-child tests and reconnect the app twice. Verify one backend result per attempt, correct active child and recovery after journal rollover. Review measured flash, heap and timing before release. |

If one branch finishes early, A can continue fault injection and migration tests. B can write the remaining mission traces and simulated grid tests. Keep authorization, hardware timing and backend acceptance open until exercised with real dependencies.

### Shared acceptance sequence

1. Register Maya and Arun from the app one at a time. Verify each first normal screen greets the correct child once before the menu. Repeat the acknowledgement and confirm no duplicate greeting. Disconnect the phone and internet, switch from Arun to Maya by card, verify “Hello, Maya” and finish 1.1. Delay the save acknowledgement. Expect no celebration until commit and one celebration afterward.
2. Reboot with no new card. Confirm A's result, no resumed movement and an empty input queue. Replay with a lower score and confirm the best stays unchanged.
3. Insert B’s card offline. Verify “Hello, Arun” appears before the menu and holding the card produces no repeat. Confirm B starts with independent progress. Save a different program in B's slot 0 and complete 1.1. Reboot and confirm B is restored.
4. Start a new attempt as B and insert A's card during movement. Verify immediate stop, cancellation and no award. Repeat during a submitted save. Only B may receive that committed result.
5. Inject a failed switch write. Verify no greeting for the requested child. Confirm a stopped, consistent selection or explicit recovery. Retry successfully and verify both program contents, progress and pet scores.
6. Reconnect and sync twice. Confirm no duplicate results and no reassignment when the app has selected the other child.

Use host fault injection for deterministic delays and write failures. Flashing, physical motion and power-cut tests require explicit authorization and safe supervision.

### Commands from the firmware repository root

Use the existing [control test runner](../../firmware/robot/test_host/control/run.sh) as the C++17 sanitizer example. The shared port test exists. Create the remaining runners during development.

```sh
bash firmware/robot/test_host/mission_contract/run.sh  # shared setup
bash firmware/robot/test_host/profiles/run.sh          # A
bash firmware/robot/test_host/storage/run.sh           # A
bash firmware/robot/test_host/missions/run.sh          # B
```

Run relevant checks on each branch and this existing baseline before integration. Use `~/.platformio/penv/bin/pio` if PlatformIO is outside PATH.

```sh
pio run -d firmware/robot
pio run -d firmware/remote
bash firmware/robot/test_host/cards/run.sh
bash firmware/robot/test_host/motion/run.sh
bash firmware/robot/test_host/transport/run.sh
bash firmware/robot/test_host/control/run.sh
bash firmware/robot/test_host/protocol/run.sh
node contracts/tools/check-fixtures.mjs
(cd blocks && npm test)
python3 blocks/tools/gen_opcodes.py --check
node tools/sync-blocks-editor.mjs --check
```
