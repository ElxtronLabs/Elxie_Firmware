# Profile storage development baseline

**Decision for Developer A, 19 December 2026.** Start A1–A3 now. Build the two-child model, storage adapters and recovery tests independently. Use the [mission developer's proposal](MISSION_ENGINE.md) as the working integration design. Agree on the actual C++ header and test fixtures before binding A4 to the engine. The proposal does not establish a production storage format, scoring policy or app protocol.

Use the [two-developer checklist](PARALLEL_DEVELOPMENT.md) for ownership and the [architecture](GAME_MODES_AND_PROFILES.md) for flash sizing, recovery and physical card behavior. The first joint milestone is **A4 + B4 on the host**. Physical registration, BLE and playable hardware missions can follow.

## First change to make

1. Under `firmware/robot/src/profiles/`, model two optional child records with stable identities. Keep the active ID separate from each slot. Use a RAM-backed repository first.
2. Add `firmware/robot/test_host/profiles/run.sh` using the [control runner](../../firmware/robot/test_host/control/run.sh) as a template. Start unlinked, register Maya and Arun in fixtures, reject a duplicate binding and a third child, then switch A → B → A. Confirm different progress, names and saved program references survive the round trip.
3. In parallel, ask Developer B for the shared `Ports.h`, `Progression.h`, fake ports and mission traces. The headers now match the game branch. Use its runner and traces when testing the durable adapter. Keep temporary test helpers local to the host tests. Avoid defining another public interface.

## Shared interface for A4

The profile branch uses the game developer's [Ports.h](../../firmware/robot/src/games/missions/Ports.h), mission types and progression rules from `feature/p5-mission-engine` at `0f9bdad`. The game developer can keep using the simulated profile in their current development branch. Robot integration will move that flag to a development-only build and inject the durable adapter into the normal build.

- Robot IDs, child IDs, generation, attempt IDs and progress revisions use 32 bits at the mission interface. The app may use a different identity format. Provisioning must associate it with a stable local ID. Never shorten an app ID to create a local ID.
- Version 1 bank fields retain their original byte widths. The decoder rejects values outside the shared range. Attempt reservations stop at the 32-bit limit without wrapping or issuing zero.
- Zoom Zoom uses mission ID 1. The base evidence bit is `0x01` and the spin bit is `0x02`. The current game provides one or three stars.
- On a card switch, stop motion and block new starts immediately. Keep the original child selected internally for any submitted save, including a conflict reread. Suppress old mission feedback. Switch and greet only after the result has a definite outcome.

Run `bash firmware/robot/test_host/mission_contract/run.sh` from the repository root. The [host example](../../firmware/robot/test_host/mission_contract/test_ports.cpp) exercises the shared interface against a RAM fake. The game branch's Zoom Zoom tests also run against these headers. The durable adapter now passes a host run with the game branch’s Zoom Zoom runner. The normal ESP32 build now connects the mission host to the durable adapter and its worker. It requires existing linked profile banks. App registration and card switching still need implementation. Use `esp32s3_sim_profiles` for RAM-only game development.

## What belongs in storage

| Scope | Contents |
|---|---|
| Device | Robot ID, reset generation, active profile ID, durable attempt reservation limit, schema version, transaction sequence and device sync revision |
| Each child | Stable ID, authorized card binding, app display name, progress revision, 22 best-star values, evidence by mission, rewards, pet state and saved program index |
| Recovery and sync | Committed attempt receipts, bounded change journal, deletion records and pending administrative operations |

The proposed `ProgressView` exposes only a revision and 22 best-star values. With one byte per mission both arrays total 44 bytes. The [full storage budget](GAME_MODES_AND_PROFILES.md#flash-budget-to-validate) also covers programs, recovery copies and staging. Serialize explicit fields and versions so a change to a C++ struct cannot silently corrupt an existing save.

| Adventure | Mission IDs | Array indices | Checkride |
|---|---|---|---|
| 1 | 1–4 | 0–3 | 1.4 |
| 2 | 5–10 | 4–9 | 2.6 |
| 3 | 11–15 | 10–14 | 3.5 |
| 4 | 16–22 | 15–21 | 4.7 |

Validate IDs before subtracting one. Keep the mapping stable. B owns the progression rules in `Progression.h`. A uses the same rules for durable updates so a checkride unlock agrees with the engine after reboot. Persist any stored unlocks and rewards in the same transaction as the result.

## Four operations to implement

| Proposed operation | Developer A's implementation | First test |
|---|---|---|
| `ProfilePort::active()` | Return a RAM snapshot of validity, robot ID, generation and stable profile ID. Report invalid while unlinked, switching or recovering. | Repeated calls require no filesystem reads. |
| `ProfilePort::allocateAttemptId()` | Reserve ranges durably ahead of use. Issue IDs from RAM. Return zero if no safe ID is available. | Reserve 1001–1100, use 1001, reboot and skip the remainder. The range size is illustrative. |
| `ProgressPort::read(profileId, generation, view)` | Check identity and generation, then copy a consistent revision and best-star array. Fail closed on unavailable data. | A and B see independent results. Reject a stale generation. |
| `ProgressPort::commit(candidate)` | Accept one immutable attempt key and outcome. Use repeated calls to return the existing transaction's status without blocking the control loop. | Delay a write, call repeatedly and verify exactly one durable award and journal entry. |

The runner binds robot ID, generation, profile ID, attempt ID and mission ID at start. Serialize selection and start so a switch between the identity read and ID allocation cancels the start. B supplies proposed stars and evidence from accepted gameplay. A validates and persists them. Only a committed result earns success feedback.

## A2–A4 implementation sequence

1. **A2** centralize mounting. Remove automatic formatting on mount failure and unsafe replacement in [Blocks storage](../../firmware/robot/src/blocks/storage.cpp). Protect existing files and distinguish verified blank provisioning from damage.
2. **A3** implement a host file adapter with fault injection and the [recovery sequence](GAME_MODES_AND_PROFILES.md#durable-writes-and-recovery). Reopen after interrupted writes. Verify the last consistent state or explicit recovery. Add reboot-safe ID reservation before issuing real attempt IDs.
3. **A4** add the bounded storage worker and port adapters. Validate the key, generation and original authorization. Check for an applied or pending key **before** comparing revisions. A lost reply can arrive after the original write already advanced the revision. Reject a changed mission, stars or evidence for the same attempt.
4. For a fresh valid result, compare the expected progress revision, retain the best stars, merge permitted evidence and calculate rewards. Commit the result, receipt, revisions and sync entry together. Reopen and verify before returning success. Never enqueue a second write for a pending key.

| Reply | Meaning and required behavior |
|---|---|
| `PENDING` | The outcome is unresolved. B repeats the same candidate and keeps motion stopped. A reconciles uncertain writes. The proposed five-second warning does not imply failure. |
| `COMMITTED` | Verified durable. B can celebrate once for the original active child. |
| `ALREADY_APPLIED` | Matching receipt found. A returns success without another award. B suppresses duplicate feedback and stale announcements. |
| `CONFLICT` | No write accepted. B rereads and revalidates the original attempt, refreshing only the expected revision for up to three retries. |
| `FAILED` | Definitively unapplied. End without awarding stars. A later play gets a new attempt ID. |

## Decisions to close with Developer B before A4

- **Types and fixtures.** Review ID widths, revision and evidence types, mission mapping and status values in one shared header. Compile both adapters against it.
- **Revision scope.** Recommend one progress revision per child plus a device-wide sync revision. An unrelated update to Arun should not invalidate Maya's candidate.
- **Evidence.** B defines bits, valid combinations and replay rules. A validates and stores them. The proposed 1.1 second-star rule is unresolved. Do not infer it from the spin bonus or hardcode thresholds in storage.
- **Receipt retention.** Agree how to recognize the last committed attempt across reboot and reject expired keys after journal eviction. With one outstanding attempt, test a durable last receipt and monotonic rejection of older IDs. Reserved but skipped IDs must never become valid submissions.
- **Switch handshake.** B stops and revokes immediately. A marks selection unavailable for new play, resolves any submitted write for its original child, then commits the new selection. A pending result must remain resolvable while `active()` is invalid. Block new attempts until resolution.

## A4 + B4 acceptance test

Run B's identical Zoom Zoom traces against both fake and durable adapters. Start Maya, submit a result, delay the reply, repeat the call and simulate a lost acknowledgement. Reopen the store and retry the same candidate. Expect one award and one journal entry. Replay with a lower score and verify the best remains. Repeat with Arun, then inject a revision conflict, a failed write, a generation change and a switch during saving. Confirm no cross-child feedback or duplicate writes. Keep host results separate from physical power-cut and timing tests.

## After the first integration

**A5** isolates programs and pet data. **A6–A7** add authorized registration, switching and [personalized OLED greetings](GAME_MODES_AND_PROFILES.md#personalized-oled-greeting). Keep the display name outside the gameplay identity. After a successful registration or card switch, send the committed child's name to the display before the menu. **A8** reconciles journal changes and snapshots with the app. Review actual app-facing changes under the [product contract process](../../contracts/README.md).

### Suggested handoff to the game developer

> I can start the two-child storage model and recovery work now. Please share Ports.h, Progression.h, the fake implementations and mission traces. Let's agree on revision scope, evidence rules, duplicate detection and the switch handshake before A4. Our first joint test will run Zoom Zoom against the persistent host store with two simulated linked children.

## A8 handoff to the app and backend

The firmware exposes an internal [sync session](../../firmware/robot/src/profiles/OfflineSyncSession.h). The product protocol must authorize the parent and robot before opening it, assign a fresh session epoch, and close it on disconnect, expiry, or revocation. These C++ types do not specify a BLE payload.

| Step | App and backend behavior |
|---|---|
| Resume | Use a cursor keyed by robot ID, reset generation and revision. A stale generation requires an explicitly authorized new snapshot. Discard pending uploads from a removed or transferred generation. |
| Read | Request pages from one transfer. Pages are pinned to one revision and may be fetched again. A journal gap falls back to a snapshot. Apply the full snapshot as the current authorized local view so absent children are removed from that view. |
| Save locally | Store the new local cursor and pending upload in one app database transaction. Send local acknowledgement after that succeeds. It does not change flash state or the cloud watermark. |
| Save to cloud | Deduplicate attempts by device, generation and attempt ID. Guard updates by generation and revision. A backend-verified acknowledgement can advance the robot's durable watermark. The robot retains its state and bounded journal after either acknowledgement. |
| Remove or reset | Agree who authorizes the operation, how the backend persists a deletion marker, and when that marker is reconciled on the robot. Backend checks must prevent a stale upload from restoring removed data. Snapshot replacement removes an absent record from the app's current view and cannot serve as proof that backend deletion completed. |

Review the app contract and shared fixtures with firmware, UI and game owners. Include repeated delivery, expired sessions, journal gaps, a switch during sync, tombstone reconciliation, and fresh-generation recovery in the acceptance tests. The current firmware keeps only a bounded set of recent mission receipts. A requirement for complete historical uploads needs a separate retention design.
