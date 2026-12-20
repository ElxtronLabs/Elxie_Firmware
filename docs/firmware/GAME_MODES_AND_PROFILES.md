# Game modes and two offline profiles on ELXIE

**Engineering proposal · 19 December 2026 · Robot firmware**

**Start mission development now.** Give the game developer a host runner, a virtual clock, scripted robot observations and two in-memory children. Give the firmware developer the same tests against a durable store. Start with **1.1 Zoom Zoom** because it exercises driving, stopping, attribution and replay without needing instruction cards. Keep simulated profiles out of production builds.

Both children can keep their data on the robot at once. Only one child plays at a time. A real saved game needs an authorized card link, a valid active child, safe control and recoverable storage. After setup, the robot can restore that child and run physical missions offline. Registering a card on every play is unnecessary.

| Work | Can start independently | What must be ready to ship |
|---|---|---|
| Adventure 1 | Rules, state transitions, hints, scoring cases, retry, replay | Accepted movement observations, calibrated sensors, safe stop, durable per-child results |
| Adventure 2 | Card editing, simulated VM traces, grid paths, checkride cases | Approved card map, shared reader, program permissions, calibrated motion, Adventure 1 unlock |
| Registration and storage | Test link transactions and power loss against a fake authorized parent | Reviewed claim and session design, backend reconciliation, physical card tests |
| App | Render fixture snapshots, mismatch prompts and sync retries | Versioned contracts and robot-confirmed state for both children |

With one developer, implement the host slice first, then the store and physical switch, then connect 1.1. Defer production wiring for the other nine missions until this path works offline for both children.

## Starting point and constraints

- [Robot build](../../firmware/robot/platformio.ini) configures 16 MiB onboard flash, DIO and no PSRAM dependency. The installed PlatformIO table `app3M_fat9M_16MB.csv` gives FFat 0x9E0000 bytes (9.875 MiB) at 0x610000, two 3 MiB app partitions and 20 KiB shared NVS. Confirm the actual partition table and free space on each target. No SD card, external storage module or repartitioning is proposed.
- [Blocks storage](../../firmware/robot/src/blocks/storage.cpp) uses FFat despite the LittleFS header comment. It mounts with formatting enabled, deletes the destination before rename and uses shared numbered slots. Fix these paths before entrusting them with either child's data. Leave pairing preferences and device calibration device-wide.
- [Code cards](CODE_CARDS.md) describes five data bits plus odd parity, codes 1–11 in use or reserved, and a RAM sequence of up to 20 steps. The current editor is a useful input source. Adventure 2 needs its own limits and authorization. A printed pattern can be duplicated.
- [Legacy GameEngine](../../firmware/robot/src/games/GameEngine.h) depends on Arduino and returns a generic score. Keep legacy IDs separate from curriculum IDs. [Product contracts](../../contracts/README.md) currently cover Free Ride. The interfaces below are internal proposals. Review and version shared changes with firmware, UI and game owners before integration.

## Component boundaries

```text
Remote / app adapters      Single card reader      Touch and sensors
          |                       |                       |
          +---------- bounded events and snapshots --------+
                                  |
                   RobotController / activity manager
                     |             |             |
              Profile service    Mission runner  Program manager / VM
                     |             |             |
                     |       Rules and progress  |
                     |             |             |
                     +------- storage worker ----+---- onboard FFat
                                  |
                         committed revisions -> sync

All motion requests -> owner and safety checks -> MotionGate -> motor HAL
```

Proposed paths relative to [robot source](../../firmware/robot/src/). Reuse existing control, safety and hardware services. Keep one writer per state domain.

| Component | Responsibility |
|---|---|
| `core/RobotController` and activity manager | Serialize selection, modes, attempts and cancellation. Check readiness, permissions, unlocks and safety. Dispatch feedback and authorized intents. |
| `games/missions/` | Portable C++17 rules with fixed-size state, monotonic time and typed observations. No Arduino, transport, filesystem or direct motor access. |
| `profiles/` | Resolve authorized bindings, manage the last active ID, isolate child data and check attempt identity. |
| `storage/` | Own mounting, versioned codecs, transactions, journal, recovery and quotas. Redirect Blocks persistence through this service. |
| `blocks/` and program manager | Reuse reader, canonical generated VM limits and validation. Bind edit, upload, run and delete to the active profile. |
| `communication/` | Validate sessions and enqueue bounded commands. Send committed snapshots and events. Callbacks cannot award stars or switch children. |

### First shared test interface

Use the [mission proposal](MISSION_ENGINE.md) and [profile storage baseline](PROFILE_STORAGE_BASELINE.md) for the four proposed port operations. Agree on these semantics before either team implements adapters. Use a deterministic host harness in `firmware/robot/test_host/missions/` and run the same scenarios against fake and production services.

1. **Begin** takes an unlocked mission, read-only progress and an immutable attempt key containing robot ID, reset generation, profile ID, mission ID and unique attempt ID. Allocate IDs from durably reserved ranges or another reviewed reboot-safe source. Skipped IDs are safe.
2. **Step** takes elapsed monotonic time and bounded observations such as accepted direction, confirmed stop, sensor value with age and validity, card action, VM outcome or cancel. Return the next phase, feedback and requested actions. Distinguish drive requests from observed execution. A rejected command earns nothing.
3. **Finish** stops motion and submits one candidate outcome with its key and expected revision. Repeat the same candidate through `ProgressPort::commit()` while pending. Handle committed, already applied, conflict or failure. Keep pending outcomes immutable. Reconcile an uncertain write by key before retry. A stale result cannot apply to the newly active child.
4. **Cancel** invalidates unfinished work, clears queued intents and revokes ownership. Safety stops preempt every phase, including storage waits. Tag queued input with a session epoch and discard stale events. On overflow stop dependent motion and require fresh input.

Example acceptance trace for 1.1 (illustrative order). Start A, observe forward, backward, left and right, then stop. Delay the store reply and assert no success yet. Commit once, repeat the reply and assert a single award. Switch to B and verify zero progress. Repeat with cancellation before stop, invalid observations, a failed commit and a late A reply. Test spin separately. Agree direction thresholds, stop evidence, spin detection and second-star criteria before physical scoring.

## Two-child data model

| Scope | Durable contents |
|---|---|
| Device | Robot ID, ownership generation, schema, transaction sequence, sync revision, two optional bindings, active profile ID or none, attempt allocator and pending administrative operations |
| Binding | Stable profile ID, app-registered display name, association ID, local card pattern, status and link transaction ID. Slot A/B is only a location. |
| Per child | Proposed progress revision, mission records for all 22 missions, best stars 0–3, approved method/bonus evidence, checkrides, unlocks, rewards, discoveries, pet score 0–100, pet checkpoint, program index and recent activity summaries |
| Per program | Profile ID, program ID, version, source, executable, size, checksum and VM compatibility metadata |
| Sync | Bounded ordered changes, deletion tombstones and snapshot boundary. Preserve earned Journal items in child state beyond change-log eviction. |
| RAM only | Current input lease, activity, attempt state, timers, sensor snapshots, unsaved edits and bounded queues. Never restore running motion. |

Load the device directory and active child's working set into RAM. Stream inactive records and program bodies when needed. Scope every read and mutation by generation and profile ID, including cached lists and pending uploads. Keep account credentials out of gameplay files. Apply the approved device credential and data protection design before storing real identities.

Compute totals from best results, capped at 30 for the first ten missions and 66 overall. A lower replay cannot reduce a best score. Merge distinct evidence only under approved replay rules. One star passes a mission. All missions in an open adventure are available. Passing its checkride unlocks the next adventure. Commit best result, unlocks, rewards, related pet changes and sync entry together. Pet decay applies only to eligible awake idle time for the active child. Checkpoint on a reviewed interval and at switches, avoiding writes per tick.

### Flash budget to validate

The [generated limits](../../firmware/robot/src/blocks/vm/opcodes_gen.h) allow eight slots and 4,096 executable bytes per program. Propose eight per child pending review. The remaining figures are engineering ceilings for a prototype.

| Allocation | Calculation | KiB |
|---|---|---:|
| Two complete metadata banks including both profiles | 2 × (8 KiB directory + 2 × 16 KiB child state + 128 changes × 192 bytes) | 128 |
| Program storage including replacement copies | 2 children × 8 slots × 2 copies × (4 KiB executable + 8 KiB source and metadata) | 384 |
| Staging and migration allowance | Shared | 512 |
| **Logical target** | **1 MiB** | **1,024** |

This is about 10% of the configured FAT partition before filesystem overhead. Measure allocation units, wear-level overhead, existing files, worst-case encoded records including headers, migration space and free heap with BLE and VM active. Enforce bounds before writing. Reserve capacity for both children and recovery. Reject oversized uploads or insufficient space without evicting another child's data. Revisit the budget if full attempt history or larger sources become required.

## Durable writes and recovery

Use two preallocated metadata files under `/ffat/profiles/`. Each bank describes **both** children at a consistent revision. Bank numbers have no relationship to child slots. Encode fields explicitly with format version, length, monotonic sequence, generation, checksum and a matching final commit marker. Stream records through a small buffer. Checksums detect accidental damage. Authorization remains a separate check.

1. **Boot stopped.** Mount once with formatting disabled. Initialize only during verified blank-device provisioning. A failed mount, unsupported newer schema or unexplained missing files requires recovery. Preserve legacy files. Offer parent-authorized import of validated shared programs into a chosen profile with enough space. Never assume the first child owns them.
2. **Select** the newest complete bank whose metadata and referenced programs validate against the authorized generation. Reject inconsistent bindings and invalid lengths. An interrupted staging write can leave the previous commit usable. If committed data appears damaged or an older bank might revive a revoked association, enter recovery and reconcile before permitting play. Never silently roll back ownership.
3. **Prepare** one transaction at a time. Check generation, expected revision, available space and power. For changed programs, invalidate the inactive bank's marker durably before reusing any copy unique to that bank. Write a copy outside the current bank's references, flush, close, reopen and verify. The current bank stays intact.
4. **Commit** by streaming the updated snapshot into the inactive bank, preserving the other child's records. Flush and verify the body before writing the final marker. Check all write, sync and close results. Reopen and validate as on boot. Only then update RAM, acknowledge the operation and emit completion. On ambiguous failure, rescan before retry. While unresolved, keep motion stopped and report a save problem.
5. **Maintain** only copies referenced by valid banks plus bounded staging. Migrate schemas by writing and validating the new version separately before retiring old data. Test firmware downgrade refusal. Keep storage outside the control loop and measure flash stalls even with a worker. Defer nonessential writes during motion. If measured wear or latency is excessive, prototype a small append log with periodic bank checkpoints and repeat fault tests.

Two files share FAT metadata and wear-level storage. This design cannot guarantee survival of filesystem damage. Prove durability on the actual board, including flush semantics and interrupted writes. If power cuts damage both banks, block release and evaluate a dedicated onboard data partition with a reviewed migration path.

### Offline synchronization

Keep a monotonic change revision within each reset generation. Include stable record and attempt IDs in committed changes. Permit retries only for a known pending attempt or return its existing result. Reject expired attempts even after journal rollover. An authorized app pulls changes after its cursor or requests a consistent snapshot if history expired. Pin the snapshot revision across pages or restart on change. Store the app's pending upload durably before advancing its local cursor. Deduplicate backend updates by generation, identity and revision. Keep cloud acknowledgement distinct from local receipt.

The [Companion BLE contract](../../contracts/product/COMPANION.md) defines the connect-time pull for all authorized linked children. The robot starts vital status telemetry after the app finishes the complete local transfer.

An expired cursor requires full replacement of the authorized local view, including removal of absent records. Retain unresolved deletion records separately until reconciled. Never let an old upload recreate a deleted child. A bounded log can reconstruct current progress but cannot promise a complete history of every play. Agree history retention before committing to the quota.

## Card registration and safe switching

Reserve disjoint profile, challenge, instruction and control patterns through a reviewed card map. Inventory all 32 patterns before printing. If the map is too small, review contextual decoding or a hardware change. Keep profile selection unambiguous in every activity. Use one debounced insertion event and require removal before accepting another. The printed pattern identifies a local choice and grants no parent privileges.

| Situation | Proposed robot behavior |
|---|---|
| No linked child | Enter setup. Allow authorized provisioning and diagnostics. Keep scored play disabled. |
| Parent adds a child | Verify claim and parent session, reserve an empty slot and stable profile ID, prompt for a physical profile card, reject duplicate bindings and a third child. Persist a pending transaction. Confirm the association with the backend, commit the binding and name locally, then greet the registered child before showing the menu. Retry the same transaction after interruption. Require a card for the first child too. |
| Normal boot | Restore the last valid linked child offline. If none is selected, request a linked card. Process any newly inserted valid profile card before allowing play. |
| Same card, unreadable card or unknown pattern | Same child is a no-op. Prompt retry on invalid input and leave bindings unchanged. For an unlinked profile card, stop and prompt for setup or a linked card before continuing. |
| App selection differs | The connected app follows the robot's committed active child. Reject mismatched writes and starts. |
| Replacement, removal or transfer | Require parent authorization, stop play, invalidate sessions and persist the pending operation. Replacement preserves the child's ID. Removal unbinds the card and records deletion. Reuse a slot only with a fresh identity. Transfer or reset establishes a new generation and rejects stale sync. Reconcile interrupted operations before access. |

**Switch A to B** even during a mission or VM run as follows.

1. Stop through the safety gate, revoke leases and invalidate queued inputs, uploads and callbacks. Cancel unfinished activity. Resolve any already submitted outcome against A only.
2. Verify B's binding and load its state into a bounded staging buffer. Include A's dirty checkpoint and the new active ID in one transaction. Serialize other switch requests until resolved.
3. On verified commit, clear A's temporary state, expose B, greet B on the OLED and then return to idle. Require a new control session and fresh eligible input. Never resume the old run.
4. On a definite pre-commit failure, retain A stopped and show the error. On an uncertain commit, reload the durable selection before exposing either child. Test reboot at every boundary.

### Personalized OLED greeting

The first normal screen after successful registration or a card-driven profile change must greet the child by the name entered in the mobile app. For example, show **Hello,** above **Maya** before the eyes or menu appear. Safety alerts always take priority.

1. The authorized app supplies the display name with the stable profile ID. Agree a bounded UTF-8 field, supported glyphs and validation with the app team before versioning the contract. Keep the name in the profile metadata budget. Use the ID for attribution even when names match.
2. After the link commits, greet the newly registered child even when adding the second slot. Use the registration's profile ID to look up the name. If the same insertion also activates that child, show one greeting. A pending link or replayed acknowledgement must never trigger another greeting.
3. After a successful card switch, read the new child's committed name locally, including with the phone offline. Discard stale greetings on another switch or unlink. A failed switch must never display the requested child's name. Proposed behavior preserves the same-card no-op and skips a greeting on passive boot restore.
4. Give the existing [LocalMenu](../../firmware/robot/src/core/LocalMenu.cpp) and [face engine](../../firmware/robot/src/blocks/face.h) a timed greeting state. Prevent the menu from overwriting it on the next tick. Use a configurable nonblocking duration, then resume the appropriate screen. Test long names with pixel-aware wrapping or scrolling and verify supported scripts on the OLED. If a name cannot render, prompt for a compatible display name in the app before completing registration.
5. Persist authorized name edits by profile ID so the next offline switch uses the updated name. Clear cached greetings on removal and keep names out of diagnostic logs.

## Delivery order and acceptance criteria

Phase references follow the supplied implementation plan. Firmware owns robot integration, games owns mission behavior, Blocks owns VM integration and UI owns app/backend reconciliation.

| Stage | Work and dependencies | Evidence to proceed |
|---|---|---|
| 1. Start together | Games builds the 1.1 host runner. Firmware builds the in-memory store and fault adapter. UI models two children. Blocks inventories card patterns. Agree typed events, attempt identity, conflict behavior and scoring examples. | One shared trace suite exercises both children, cancellation, retry and stale events with no hardware. |
| 2. P1–P3 foundations | Validate motion ownership, stop and sensor services. Review P2 contracts and P3.1 claim/session design before integrating P3.2 storage. Implement safe mounting, codec, migrations, program isolation and journal. | Reboot restores both profiles. Injected faults preserve committed state or enter explicit recovery. No automatic format. |
| 3. P3.3–P3.5 | Connect parent onboarding, card binding, switching and offline sync. Exercise pending links and deletions. | Switch during drive, mission, program and upload. No inherited movement, data leakage or duplicate awards. |
| 4. P4.1–P4.3 | Connect the same 1.1 rules to real observations and storage. Integrate Android progress and mismatch handling. | Link A and B. Disconnect phone and internet. Complete 1.1 as A, reboot, switch to B, play and reboot. Reconnect and sync twice. Verify each attempt exactly once against the right child. |
| 5. P5 | Finish Adventure 1, Feed Me, pet checkpoints, idle and sleep. | Checkride unlocks Adventure 2 for the earning child alone. Verify replay and awake-only decay across switches. |
| 6. P6 | Integrate authorized card editing, VM, grid calibration, Adventure 2 and optional 2.6 editor. | All ten base missions work offline after setup. Interrupted edits preserve saved programs. The bonus cannot enable the unrestricted editor. |
| 7. P8 regression | Repeat the project baseline, new suites and supervised physical tests on release hardware. | Record measured latency, heap, flash usage, endurance estimate, recovery outcomes and unresolved release risks separately from host results. |

### Mission test backlog

| Mission | First deterministic case | Physical integration check |
|---|---|---|
| 1.1 Zoom Zoom | Four directions and stop, missing direction, spin bonus | Confirm accepted motion and stop evidence |
| 1.2 Go & Stop | Five signal rounds, misses and three consecutive clean rounds | Tune signal timing and stopping tolerance |
| 1.3 Park in the Garage | Valid near-wall stop, bump, stale distance, repeat | Measure distance validity and collision evidence |
| 1.4 Special Delivery | Distance then stop, gentle deceleration | Calibrate travel estimate and checkride unlock |
| 2.1 Dance Party | At least three instructions and five-card bonus | Validate executed sequence and completion |
| 2.2 Mix It Up | Reorder with Oops and compare two dances | Verify insert, remove, Go and Clear behavior |
| 2.3 Find the Cake | Finish three squares ahead, Happy at end | Measure accumulated drift |
| 2.4 Guess Where! | Secret runs and contextual touch confirmation | Verify touch stop takes priority during motion |
| 2.5 Catch the Star | Two ahead and one left with a turn, alternate route | Check heading and quarter-turn error |
| 2.6 Dodge the Rock | Reach one ahead and one right, reject any path through the square ahead, test fifth celebration instruction | Verify path evidence, separate optional editor bonus and constrained execution |

Record grid positions as estimates unless independently measured. Agree replay rules, bonus evidence, tolerances and behavior on invalid sensors before accepting each mission. Keep all timing and calibration values in shared configuration.

### Verification checklist for implementation

- Add deterministic host suites under `firmware/robot/test_host/{missions,profiles,storage}/`. Run with sanitizers. Test full quotas, truncated files, wrong version, corrupt lengths, failed flush, power loss at each write, stale sessions, queue overflow and duplicate completion.
- Fill both children with different programs in the same numbered slots. Change, delete and migrate one. Compare the other's decoded records and program bytes before and after reboot. Force journal rollover and verify snapshot recovery, including deletion and reset.
- Run the root AGENTS.md baseline before integration, including robot and remote builds, existing host tests, contract fixtures, Blocks tests, opcode and editor checks. Keep generated IDs and factory tools intact.
- On authorized supervised hardware, test actual reader patterns, low power, controlled power cuts, failed mounts, control-loop latency during writes and safe stopping. Set release thresholds from reviewed requirements and measured results.

## Planning references

The supplied core documents informed this proposal. ELXIE_CORE.md defines curriculum and child behavior. ARCHITECTURE.md defines ownership and switching. PROTOCOLS.md covers durable events and sync. IMPLEMENTATION_PLAN.md sets phase dependencies. SYSTEM_AUDIT.md identifies profile, pet and storage gaps. BASELINE_VERIFICATION.md records earlier checks in another workspace. Those results do not validate this proposed implementation.
