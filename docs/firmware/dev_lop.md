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

## A5 — Per-child saved program storage

- Added [ProfilePrograms](../../firmware/robot/src/storage/ProfilePrograms.h) with list, load, save and delete operations for an authorized active child. File names include the robot ID, reset generation, profile ID, slot and copy. Each profile gets eight bounded slots using the canonical 4 KiB executable limit and VM validator.
- Added a bank preparation step to [ProfileBanks](../../firmware/robot/src/storage/ProfileBanks.cpp). It invalidates the inactive bank, then writes, syncs and verifies the replacement executable before committing the child's new slot reference. Deletion commits an empty reference so an interrupted operation cannot expose a stale program. Two fixed copies per slot bound replacement storage for each linked profile.
- Changed the VM validator's instruction boundary scratch buffer from shared static storage to invocation-local storage so future worker validation can coexist with legacy Blocks validation.
- Extended the storage suite with two children using slot 0, list metadata, reopen and exact byte comparison, stale generation rejection, quota and malformed file rejection, partial write and failed readback recovery, commit acknowledgement loss and isolated deletion.
- This is a worker-side storage backend. The existing Blocks menu and upload protocol still use their shared legacy slots. Connecting those entry points needs a profile-aware activity and session handoff, plus a refreshed mission store snapshot after program mutations. Editable sources, legacy import and cleanup of removed-profile files remain later work. Pet scoring rules and the switch-triggered checkpoint are still open.
- Verification passed for both ESP32-S3 build environments and the storage, cards, profiles and missions host suites. An additional fault test checked that a failed bank invalidation leaves the older executable copy intact.

## A5 — Connect per-child storage to the Blocks launcher

- Added bounded list, load, save and delete requests to the existing storage worker in [MissionStore](../../firmware/robot/src/profiles/MissionStore.cpp). Each request carries the active child's ID and generation. The worker reloads the committed snapshot after a program operation so a later pet or mission save preserves program references.
- Connected [My Programs](../../firmware/robot/src/blocks/app.cpp) to the active child's list and asynchronous loads. The launcher drains or discards completed requests after leaving and checks the Licence before running an unrestricted saved executable. Shared legacy slots remain available for unlinked operation. A protected store with no valid active child cannot fall back to those slots.
- Limited the legacy Blocks BLE channel to handshake and ping on a protected robot. It cannot prove which child's session is authorized, so it cannot upload, list, delete, run or receive private program status. The storage worker supports writes for the future authorized app entry point.
- Extended the host test to cover queued program operations, inactive-child rejection, pending replies, and preservation of a program save across a pet checkpoint. Physical launcher checks, editable source storage and app authorization remain open. The next section is A6, covering authorized registration and the child's stored display name.
- Storage, mission ports, missions and cards host suites passed. Both ESP32-S3 environments built after loading the generated VM enum declarations before the OLED color macros.

## A6 — Recoverable profile registration

- Added the internal [ProfileRegistration](../../firmware/robot/src/storage/ProfileRegistration.h) service. It stages one child's local ID, app display name and physical card pattern in a pending transaction. It rejects invalid names, conflicting child IDs, duplicate cards, a third child, stale device generations and existing instruction card patterns.
- Added bank format version 3 for the pending association and committed link IDs. Banks still read versions 1 and 2. A version 2 bank was reopened and converted to version 3 in a compatibility check.
- Confirmation matches the original device, generation, child, transaction and card. It commits the association before returning a one-time greeting event. The first child becomes active when there is no selection. Registering the second child produces that child's greeting without changing the existing selection. A reissued confirmation returns the committed status without another greeting.
- Added host tests for reboot before confirmation, duplicate submissions, missing and invalid cards, write failure, lost acknowledgement, second-child isolation and third-child rejection. A store with a pending registration keeps the legacy Blocks path out of the protected slots.
- The service expects an already-authorized parent request, a fresh debounced insertion from its registration window, and a trusted backend confirmation. It remains internal because the current product contract supplies none of those app-facing operations. The test patterns do not establish the production card map. Production worker dispatch, backend reconciliation and OLED rendering remain to be connected.
- Verification passed for the storage, profile and mission-port host suites and both ESP32-S3 build environments.

## A6 — Connect the registration worker, card reader and greeting

- Added trusted worker requests for initial profile-bank provisioning, arming a registration capture, and confirming a link. Arming requires an empty card slot, and the existing debounced reader routes one accepted insertion to the worker. The pending association is available for backend reconciliation after reboot.
- Connected committed greeting events to the home OLED. The menu waits while the greeting is visible, long names scroll, and pairing, low battery and other activities take precedence. The screen event carries the registered child's name even if the second registration leaves the first child selected.
- Verified initial setup, cancelled capture, stale generation rejection, instruction card rejection, durable confirmation and greeting deduplication in host tests. Both robot build environments passed.
- Live enrollment still needs the reviewed parent-session/backend contract and physical pattern map. The default card mask is empty. Neither the old BLE protocol nor the local menu can authorize a registration. The OLED font supports a limited glyph set that must be checked when agreeing the mobile name field.

## A7 — Durable selection transaction

- Added a storage-worker request for selecting a linked card. It refuses an unknown card, leaves the already active child unchanged, and waits while a previous write is in flight. The controller must stop and settle the old activity before submitting this request.
- The selection commits the previous child's latest RAM pet score and the new active ID in one metadata write. The previous child remains selected during the write. A failed selection retains the previous child and produces no greeting. Only verified commit publishes the new selection and a greeting from its saved name.
- Added tests for a card arriving during a mission save, a failed selection, a lost acknowledgement, correct two-child attribution, and reboot into the committed child. Passive reboot does not create a greeting.
- The live card handler still needs to stop the controller and VM, revoke control, block fresh starts while settling the mission, and submit the selection after that handoff. This is the next A7 step.
- The storage, profile and mission-port host suites passed. Both ESP32-S3 environments built successfully.

## A7 — Route physical cards through the control handoff

- Poll the existing debounced reader before app or remote input. A different linked card stops the Blocks VM and wheel output, ends the current activity, revokes app control and holds new start requests during the switch. The same card leaves play unchanged. An unassigned pattern does not select a child.
- Drain queued and partial BLE input while the switch is in progress. Discard remote input until the switch settles, then require a centered stick with all buttons released before a later packet can navigate or drive. Old app control frames cannot use the revoked session.
- Finish any already-submitted mission save silently for the original child before queuing the selection transaction. Success shows the new child's saved name after commit. A failed switch stays stopped on the previous child and shows an error. An unresolved write keeps controls blocked and shows a waiting message.
- Wait for the first card-reader debounce on startup of a profiled robot so a card already in the slot can select its child before controls are accepted. With an empty slot, use the stored selection without a greeting.
- Added host checks for the initial insertion, an unchanged remote owner still requiring neutral input, mission-save ordering and rebinding after reboot. Hardware motion, OLED timing and power loss remain to be checked on a supervised board. App profile-mismatch handling needs the future authorized app profile protocol.
- Verification passed for both ESP32-S3 builds and the cards, motion, control, transport, missions and storage host suites.

## A8 — Offline sync reads

- Added [ProfileSync.h](../../firmware/robot/src/profiles/ProfileSync.h) and read-only methods on the profile store. A cursor is scoped to robot ID, reset generation and committed revision. The trusted parent-session adapter can request the current cursor, a bounded mission batch, or a consistent copy of both linked children's committed progress.
- Delta reads return the same attempt IDs and revisions when retried. If the journal has rolled over or a pet, program or profile update created a gap, the reader returns no partial batch and requests a full snapshot. A stale generation or future cursor also yields no child records.
- Snapshots carry the active child, linked IDs, best stars, evidence, pet score, rewards, program-slot occupancy and recent mission receipts at one revision. They omit names, physical card patterns, pending links and executable bytes. The receiver can replace its authorized local view at that boundary. The copied snapshot stays fixed if the worker commits another update.
- Host tests cover pending vs committed results, repeated reads, missed revisions, rollover, captured snapshot consistency, two-child isolation, restart and old-generation rejection against a new empty store. Existing mission and shared-port host tests also passed.
- The firmware core exposes no BLE sync command. App pagination, local and cloud acknowledgements, deletion tombstones and reset/unlink reconciliation still need the approved profile contract and lifecycle implementation. A snapshot reports current authoritative state and the bounded recent receipts, without promising a complete play history.
- Both ESP32-S3 build environments passed after the A8 sync read changes.

## A8 — Paginated transfers and cloud acknowledgement

- Added [OfflineSyncSession](../../firmware/robot/src/profiles/OfflineSyncSession.h) for an authorized session adapter. It serves a fixed snapshot or mission batch, permits page retries, rejects stale session and transfer IDs, and acknowledges local receipt only after all pages have been served.
- Added a separate durable cloud watermark to bank format version 4. The storage worker accepts it only from a trusted backend-verification caller, checks the robot, generation and revision, and refuses rollback. Acknowledgements preserve progress and the journal and never increment the sync revision. Older bank formats remain readable. A version 3 bank was migrated and reopened with the new watermark.
- Added tests for a write during pagination, lost pages and replies, incomplete local acknowledgement, stale generations, interrupted cloud acknowledgement, reboot persistence and acknowledgement rollback. The storage suite passed.
- Added the app/backend handoff to the baseline. Product BLE authorization, verified backend receipts, and unlink/reset tombstone reconciliation still require a shared implementation with the app and backend.
- Both ESP32-S3 firmware builds passed after the transfer and acknowledgement changes.

## Implementation and test reports

- Added PROFILE_SYSTEM_REPORT.md and PROFILE_SYSTEM_TEST_REPORT.md. Updated the documentation index and reran the firmware host checks used in the report. Physical and app/backend acceptance remain pending.

## A8 — Cardless Bluetooth fixture for app integration

- Added the explicit `esp32s3_sync_fixture` build. It uses a separate FFat directory, seeds fictional profiles only on an empty fixture store and retains updates across reboot. The fixture does not initialize actuators or advertise the Blocks BLE service.
- Added the fixture-only capability and begin, page and local acknowledgement operations over the existing product envelope. The adapter reuses pinned offline sync, invalidates transfers on disconnect or revocation, and expires idle transfers. Acknowledgements leave the cloud watermark and journal alone.
- Added USB commands to update only Maya's score, inspect the committed revision and revoke a transfer. The fixture update is a bench operation rather than a Zoom Zoom scoring change.
- Added the [versioned fixture contract](../../contracts/product/SYNC_FIXTURE.md), example frames and host tests covering actual protocol responses, retries, expiry, a pinned view during a flash update, and restored data after reopening the banks. The physical registration contract remains a proposal until parent authorization, backend confirmation and card mapping are agreed.
- Normal and fixture ESP32-S3 builds passed. The normal linked image contains none of the fixture capability, USB mutation command or fixture storage path. Fixture, storage and existing product protocol host tests passed. Physical BLE and power-cycle testing remain pending.

## Adventure 1 integration

- Merged the game branch into a dedicated `integration/profile-adventures` branch off `feat/profile-storage`. The robot menu starts all four Adventure 1 missions. Each mission saves through the two-child flash store using its own score and evidence rules. The profile switch still settles a pending result for the original child before selecting the new child. The simulator and cardless Bluetooth fixture remain separate builds.
- Added an end-to-end host test that plays all four missions through the storage worker, checks that success feedback waits for a commit, and reopens the banks to verify that only the child who played receives the scores and Special Delivery unlock. The runner can calculate the next adventure's unlock from that result. Playable missions in this merge cover Adventure 1.
- Passed the three ESP32-S3 builds, ESP8266 remote build, firmware host suites, contract fixtures, Blocks tests and generated opcode checks. The editor sync check still reports an existing `js/compiler.js` mismatch with the separate UI checkout.
- Garage retains the standard 15 cm obstacle stop, which can prevent reaching its 7–14 cm scoring window. Check safe stopping distance before approving a closer threshold. Special Delivery's distance estimate also needs hardware calibration. The integrated firmware has not been flashed or driven.

## Robot build and flash guide

- Added the [robot build and flash guide](ROBOT_BUILD_GUIDE.md) with the three PlatformIO environments, compile and upload commands, USB port troubleshooting, and steps for checking what booted.
- Linked the guide from the [documentation index](../README.md).

## Simulated-child bench flash

- Built and uploaded `esp32s3_sim_profiles` over `/dev/ttyUSB0` on a supervised robot with the wheels clear. The uploader verified the flash writes. After reset, the USB boot log confirmed `[MISSIONS] Simulated child, RAM-only progress`. Verification covered upload and boot only.
- Diagnosed a mission returning to the Games menu. The live log showed Zoom Zoom start, then cancel as the robot reading fell from 49% to 26%. The remote reported 0%. Added the battery check and `battery?` command to the [build guide troubleshooting table](ROBOT_BUILD_GUIDE.md#troubleshooting). A repeat with charged hardware is pending.

## Mission start and stop feedback

- Blocked new Games-menu attempts when the robot reports a low battery and added an OLED and USB serial notice. For an interrupted mission, report a low battery, remote input loss, loss or change of control, head touch, or a forward obstacle. Keep the selected mission visible after the notice. Existing motion and battery stop rules still apply.
- Compiled all three ESP32-S3 environments. Mission, motion and control host suites passed with leak detection disabled for the sandbox.
- Flashed the updated `esp32s3_sim_profiles` build and confirmed its startup over USB. The robot reported 48% at boot and 42% at the end of the check. The remote reported 0% when visible. The post-upload capture contained no mission attempt, so on-robot notice and gameplay checks remain pending.
- The bench operator subsequently completed Zoom Zoom on the updated build and saw the **Low battery** notice when selecting other missions. The exact voltage at those selections and completion of the other missions remain unverified.

## Return to the normal robot build

- Flashed `esp32s3_dev` over `/dev/ttyUSB0` on the supervised robot. The uploader verified the flash writes, and the USB log confirmed normal startup through BLE and paired-remote initialization. Profile contents and gameplay were not checked.

## Switch back to simulated profiles

- Reflashed `esp32s3_sim_profiles` over `/dev/ttyUSB0`. The uploader verified the flash writes, and the startup log confirmed `[MISSIONS] Simulated child, RAM-only progress`. The updated mission-stop notices are included.

## Diagnose intermittent mission exits

- Captured two exits on the reconnected robot. Zoom Zoom returned to the menu at a reported 62% with no logged safety stop. The operator reported no Back-button press. Go & Stop logged a low-battery stop with a subsequent robot reading of 7.58 V and 31%. These readings come from the robot’s current calibration.
- Changed the mission log to distinguish completion and its star count, cancellation and save failure. The mission host previously logged cancellation when the controller cleaned up a completed attempt. A Back-button exit now also has an explicit OLED and USB notice.
- Compiled all three ESP32-S3 environments, passed the mission engine host suite with leak detection disabled for the sandbox, and uploaded the updated simulator with flash verification. The USB serial adapter returned an I/O error after flash and did not reopen during the retry window. A post-upload mission trace is pending.

## Restore the earlier mission stop rules

- Restored the `integration/adventures` (d2edfc2) mission behavior for these conditions. A low robot battery now only gives the battery warning and no longer blocks a start or ends a mission. An expired remote lease or a head touch stops the wheels but leaves the mission open. During a mission, an obstacle blocks forward driving at the mission's own distance. Garage uses `PARK_STOP_CM` / `PARK_CLEAR_CM`. The obstacle no longer ends the attempt. Automatic obstacle back-off applies only to Free Ride.
- Kept the newer rules: a change or loss of control owner, a profile switch, or the Back button ends the mission with a notice. Missions start only from the remote.
- Compiled `esp32s3_dev` and `esp32s3_sim_profiles` and passed the control, mission, motion and transport host suites. Uploaded `esp32s3_sim_profiles` over `/dev/ttyUSB0`, and the uploader verified the writes. After the upload, the robot printed only card-reader output. No mission was played, and Garage's stopping distance remains to be measured in a supervised test.
