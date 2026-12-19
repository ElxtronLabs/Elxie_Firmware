# Profile storage development log

## A1 — Two-child profile model

- Added [ProfileState.h](../../firmware/robot/src/profiles/ProfileState.h) and [ProfileState.cpp](../../firmware/robot/src/profiles/ProfileState.cpp). The RAM directory holds two child records with separate progress, evidence, pet scores, rewards and program IDs. It stores the app display name as bounded UTF-8 and tracks the active child by stable ID. It rejects duplicate IDs or card patterns, invalid names, a third child and stale progress reads.
- Added [profile host tests](../../firmware/robot/test_host/profiles/test_profiles.cpp) and a runner covering registration fixtures, validation, A → B → A isolation and invalid restore. The directory expects its caller to authorize mutations. Card routing and OLED behavior belong to later stages.

## A2 — Safe volume mounting and existing Blocks saves

- Added [FlashVolume](../../firmware/robot/src/storage/FlashVolume.cpp) as the single owner of FFat mounting. Normal boot disables format-on-failure. The explicit factory entry point checks the entire partition for erased bytes and refuses any programmed partition. Call it before mounting and with exclusive flash access. Factory workflow integration and board verification remain open.
- Updated [Blocks storage](../../firmware/robot/src/blocks/storage.cpp) to sync a staged file before replacement. It preserves the previous file as a backup and reads that backup when an interrupted replacement leaves the main path missing. Slot deletion removes the backup before the main file so a successful delete cannot reveal the backup. Existing paths for settings, calibrations and saved programs are preserved.
- A failed mount leaves data in place. A factory-blank board requires provisioning before Blocks can persist data. The legacy replacement scheme depends on FAT filesystem integrity and board-level sync behavior.

## A3 — Recoverable profile storage

- Added [ProfileBanks](../../firmware/robot/src/storage/ProfileBanks.cpp) with a versioned little-endian metadata record, length, sequence, CRC and staged or committed marker. It reads and verifies the inactive bank before writing and verifying the commit marker. Loading picks the newest valid commit and reports recovery when it detects malformed committed data or a missing bank. Provisioning refuses to replace an existing or unresolved store.
- Added [ProfileBankFiles](../../firmware/robot/src/storage/ProfileBankFiles.cpp), an adapter for pre-existing directories that checks read, write, flush, sync and close results. Linux host tests use real files. The default robot path is `/ffat/profiles`. The eventual profile service creates that directory during authorized setup and owns all bank access.
- Added durable attempt range reservation. The first ID is returned only after the range is committed. Reopening the store skips the unused portion of a previously reserved range. Storage calls are synchronous primitives for use outside the control loop.
- Added [storage host tests](../../firmware/robot/test_host/storage/test_banks.cpp) and a runner covering interrupted writes, partial records, ambiguous commit, failed readback, corruption, on-disk reopen and reservation overflow.

## Verification and remaining work

- Profile, storage and mission port host suites passed with AddressSanitizer and UndefinedBehaviorSanitizer. Leak detection was disabled for the sandbox run because LeakSanitizer requires access the sandbox tracing mode blocks.
- The ESP32-S3 robot firmware build passed under PlatformIO. This verifies compilation and linking. Board behavior and timing still need hardware measurement.
- Existing cards and product protocol host suites passed. Document links and whitespace checks passed.
- A4 still needs the storage worker, mission result receipts, journal and integration with the game developer's actual runner. A5–A8 cover program blobs, pet checkpoints, registration, safe switching and sync. The stored name is ready for later OLED integration.
- The host tests exercise logical transaction failures. They cannot establish how shared FAT metadata behaves through a real board power cut. Recheck provisioning, existing Blocks data and both profile banks on supervised hardware before enabling real profile writes.

## A4 — Align the shared interface

- Adopted the game branch's `Ports.h`, `MissionTypes.h` and `Progression.h` at `0f9bdad`. The profile model now uses the same 32-bit IDs and progress view. The host fake covers the full commit reply, including revision and best stars.
- Kept the version 1 bank encoding compatible. The decoder rejects oversized IDs and revisions, and the reservation helper refuses to cross the 32-bit limit. Verified that the updated code can reopen a bank written by the original A3 binary.
- Recorded the agreed switch order and the development-only simulated profile plan in the baseline. The agreed behavior belongs to the adapter and controller wiring.
- Profile, storage, mission port and the game branch's Zoom Zoom tests passed under the sandbox with leak detection disabled.
- ESP32-S3 firmware compilation and linking passed after the interface change.

## A4 — Durable Zoom Zoom results

- Added [MissionStore](../../firmware/robot/src/profiles/MissionStore.cpp) implementing both game ports. Activity calls enqueue one fixed-size request and poll it in RAM. The separate storage service entry point reserves IDs and writes or reconciles results. The adapter accepts only the two agreed Zoom Zoom outcomes.
- Added a bounded eight-entry mission journal to the profile bank. Each entry acts as a receipt with the immutable attempt identity, outcome, best score and revisions. Best stars, evidence and the receipt are committed together. Replays cannot lower a best score, repeat a retained result or revive an expired attempt.
- Added version 2 encoding for the journal while retaining version 1 decoding. A version 1 bank was converted and reopened with version 2. Older firmware must enter recovery if rolled back after the first new-format write.
- Extended storage tests for pending polls, revision conflicts, lost acknowledgements, failed writes, restart, lower-scoring replays and journal rollover. The profile, storage and mission port suites and ESP32-S3 build passed. A separate host integration ran the game branch's real Zoom Zoom runner through one committed result and rebooted the file-backed store to check both children.
- The ESP32 worker task and controller hookup remain open. The host integration drives the worker entry point explicitly. It does not exercise the physical card switch, OLED greeting, FAT power loss or the simulator build flag.

## A4 — Wire the storage worker and mission host

- Imported the Zoom Zoom runner, robot adapter and host suite from `feature/p5-mission-engine` at `0f9bdad`. Kept the shared port headers already present on this branch.
- Normal robot setup loads the profile banks after Blocks mounts FFat. It starts one FreeRTOS worker to service the mission store and passes the store to the mission host. Setup opens existing profile banks and leaves the mission unavailable when there is no usable linked child. Authorized registration and initial bank creation remain separate work.
- Made `esp32s3_dev` the default build using real storage. Added `esp32s3_sim_profiles` for the simulated child and RAM-only progress.
- Mission driving still goes through the motion gate. The controller requires a centered stick at start, stops when drive permission ends, and ends the active mission on input expiry, owner change, low battery or head touch during movement. An obstacle cancels a mission with forward input blocked. Automatic obstacle back-off stays in Free Ride.
- Added the Zoom Zoom trace to the storage suite. It drives the actual mission runner through a pending save, checks that celebration follows the commit, and reopens the store to verify attribution and isolation.
- Robot host suites, contracts and generated opcode checks passed. The Blocks editor sync check reports a difference in the sibling app's `js/compiler.js`. No UI or generated compiler files were edited as part of this work.
- Card-driven switching, registration and greeting remain open. The agreed sequence stops motion before resolving the previous child's save and changes the display only after the new selection commits. Physical power-loss behavior and control timing still require supervised board testing.
- Both robot environments and the ESP8266 remote built successfully. The linked normal image contains the durable mission store, and only the simulator image links the simulated profile. The Blocks baseline passed in a temporary checkout with locked dependencies.

## A5 — Per-child pet checkpoints

- Added pet score reads and updates to [MissionStore](../../firmware/robot/src/profiles/MissionStore.cpp). Each call checks the active child, robot and generation. Updates remain in RAM until the existing storage worker checkpoints them.
- Used a provisional 60-second minimum interval for periodic checkpoints. Added a forced checkpoint for a future switch or shutdown caller. A request can report clean, deferred, pending or failed. The worker preserves the previous committed score on failure and retains the newer RAM value for retry.
- Pet and mission writes share the same mailbox. A mission result can wait for a pet write without releasing its attempt identity. Pet writes advance the device sync revision while leaving mission progress and its receipt journal intact. Sync must treat revisions missing from the mission journal as requiring a snapshot.
- Added storage host coverage for the inactive child, stale generation, invalid score, write coalescing, changes during a checkpoint, mission overlap, failed save, forced retry and reboot isolation.
- This is the first part of A5. Program slot isolation is next. The current pet animation does not change the persisted score. Pet reward and decay rules still need agreement, and A7 will supply the switch caller.
- A5 checkpoint verification passed the storage, profile and mission host suites and both ESP32-S3 build environments.
