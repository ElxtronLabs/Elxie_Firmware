# ELXIE profile system implementation report

Review baseline `feat/profile-storage` at `df68c8e`. This report covers the firmware delivered through A7 and the A8 work currently in the branch. Use the [verification report](PROFILE_SYSTEM_TEST_REPORT.md) to see what has passed and what still needs a test. The [development log](dev_lop.md) records changes in the order they were made.

## What we have today

The robot can keep two children’s progress, pet scores and saved programs in its onboard flash. It keeps one child active at a time. The child’s name is stored with the card assignment so the robot can greet the child while offline. A card selects an already-linked child. Parent authorization is required to create that link.

Zoom Zoom is the game connected to this system. Its tests run with the real mission runner and the storage implementation. The firmware can prepare recent changes or a full snapshot for an authorized app. The current app-to-robot protocol still needs the authorized registration and sync connection. A fresh robot running the normal build has no guest profile or live app enrollment flow.

| Term | Meaning |
|---|---|
| Profile ID | A stable number the robot uses for a child. The name, card pattern and slot do not determine who owns the data. |
| Generation | The identity of the current ownership/reset period. A cursor from an older generation cannot be used to read changes for a new one. The reset workflow itself is pending. |
| Revision | A counter for committed changes. Each child has a mission progress revision, and the device has a separate sync revision. |
| Bank | One of two files that can hold a complete copy of the profile metadata. Both banks live on the same onboard filesystem. |
| Attempt ID | The number assigned to one mission playthrough. Its receipt lets the robot recognize a repeated save. |
| Snapshot | A copy of the current committed sync data for both linked children, taken at one device revision. |
| Cloud watermark | The highest revision the robot has recorded as confirmed by a trusted backend adapter. |

## A1–A8 in plain terms

| Section | What was implemented | What is still open |
|---|---|---|
| **A1 — Profile model** | Two child records and one active selection. Each child has a stable ID, app display name, card pattern, mission progress, pet score, rewards and program references. The model rejects duplicate IDs or cards and a third child. The mission interface uses 32-bit numeric IDs. | Agree how the app’s child and robot identities map to the robot’s numeric IDs during enrollment and sync. |
| **A2 — Safe flash setup** | The normal build mounts the existing onboard FFat partition with auto-format disabled. A separate factory-only routine checks that the partition is erased before provisioning. Legacy Blocks saves retain a backup during replacement. Existing shared slots and calibration paths are preserved. | Verify the factory procedure on a blank board, an existing board and a failed mount. |
| **A3 — Storage recovery** | Two metadata banks carry a version, sequence, checksum and commit marker. The worker stages and verifies the replacement before publishing it. Reboot chooses the newest valid committed bank or reports recovery when it cannot establish a consistent state. Attempt IDs are reserved ahead of use so reboot can safely skip unused numbers. | Verify real FFat behavior during interrupted writes. Both files share FAT metadata, so host tests cannot establish recovery from filesystem-wide damage. |
| **A4 — Zoom Zoom results** | Imported the game developer’s Zoom Zoom runner and connected it to the profile worker. A mission binds its child and attempt at start. Best stars, evidence, receipt and revisions commit together. Success feedback waits for the save. Retrying a saved attempt has no second award, and a lower replay preserves the best score. | Verify gameplay, scoring observations and motion on the robot. The adapter accepts the agreed Zoom Zoom outcomes. Additional missions need their own rules and evidence. |
| **A5 — Programs and pets** | Each child has eight executable slots, each up to 4 KiB. The worker verifies a replacement before committing its slot reference. The local My Programs menu shows the active child’s list, and unrestricted runs require the Licence. Pet scores can be held in RAM and checkpointed per child. Switching writes the old child’s latest score with the new selection. | The pet animation does not drive the stored score. Agree scoring and decay and confirm the provisional 60-second checkpoint interval. Authorized app uploads, editable program source, legacy import and obsolete program-file cleanup are pending. |
| **A6 — Registration and greeting** | Firmware can provision empty profile banks, arm the shared reader for one insertion, save a pending link and confirm the exact child/card transaction. A committed link generates one OLED greeting with the saved name. A retry does not repeat the greeting. The first child becomes active. Registering the second greets that child and preserves the existing selection. | Live enrollment needs the reviewed parent/device session, trusted backend confirmation and approved physical card patterns. The production mask currently accepts no new profile card patterns. The name policy and OLED font coverage need review. |
| **A7 — Switching and boot restore** | A different linked card stops motion and the Blocks VM, revokes app control and discards queued input. A submitted result settles for the old child. The worker commits the old child’s pet checkpoint and the new active ID before greeting the new child. The active card leaves play unchanged. Boot restores the stored selection and checks for a card before accepting controls on a profiled robot. | Supervised tests for stopping, greeting timing and power loss are still open. App-selected profile mismatch, rename, replacement and unlink need the authorized app lifecycle. |
| **A8 — Offline sync** | The internal service reads committed mission changes. If history is missing, it serves a snapshot pinned to one revision across pages. Local receipt and verified cloud acknowledgement are separate. The cloud watermark is durable and advancing it preserves progress and the journal. Stale generations and future cursors are rejected. | No product BLE sync command is enabled. App storage and uploads, backend verification and deduplication, and unlink/reset tombstones still need an end-to-end contract and implementation. The eight retained mission receipts do not cover every playthrough. |

## Overall flow

1. **Start up.** Mount onboard flash without formatting. Load the newest valid profile bank. Restore the committed child and check the card already in the reader. With an empty slot, restore silently.
2. **Register a child.** The intended live flow starts with an authorized parent request. With the slot empty, the reader waits for a fresh card insertion. The worker saves the association as pending, then commits the name and card after trusted confirmation of that exact transaction. The OLED greets the registered child after commit. The firmware steps are available internally. The authorized app and backend entry points are pending.
3. **Play.** Zoom Zoom binds the attempt to the current child before play. The motion gate controls wheel output. The activity loop polls the result while a separate worker writes to flash. The robot celebrates only after the result commit is verified.
4. **Change child by card.** Stop motion and clear control first. Cancel an unfinished attempt or let an already-submitted result settle for the old child without announcing it to the new one. Save the old pet checkpoint and new active ID together. Greet the new child, then require neutral remote input followed by fresh input. If the selection definitely fails, keep the previous child stopped and show an error. If the outcome is uncertain, hold controls until storage can establish it.
5. **Sync later.** The intended app reads from its last cursor. It obtains recent changes or a pinned snapshot, applies all pages locally and then acknowledges local receipt. A separate verified backend receipt advances the durable cloud watermark after backend persistence. No radio connection is required to save gameplay. The app/backend transport is pending.

### Technical boundaries that matter

- The normal build `esp32s3_dev` uses the profile store. The explicit `esp32s3_sim_profiles` build provides a development child with RAM-only progress. [PlatformIO configuration](../../firmware/robot/platformio.ini)
- The configured robot uses 16 MiB onboard flash with an approximately 9.875 MiB FFat partition. The earlier 1 MiB profile storage estimate remains a planning budget. Actual free space, peak heap and write timing still need measurement. [Storage budget](GAME_MODES_AND_PROFILES.md#flash-budget-to-validate)
- Bank format version 4 reads versions 1–3 subject to current field validation. Once the new firmware writes a newer bank, an older build may require recovery. [Bank codec](../../firmware/robot/src/storage/ProfileBanks.cpp)
- A protected profile store does not fall back to shared Blocks slots. Its old BLE channel allows handshake and ping only because it has no child-session authorization. Unlinked use retains the shared legacy slots. [Blocks launcher](../../firmware/robot/src/blocks/app.cpp) · [Legacy BLE guard](../../firmware/robot/src/blocks/link.cpp)
- Sync snapshots contain committed progress, evidence, pet score, rewards, active ID, slot occupancy and recent mission receipts. They omit names, card patterns, pending links and executable bytes. A profile, program or pet change can create a gap in the mission journal. A gap requires a full snapshot before the reader can advance its cursor. [Sync types](../../firmware/robot/src/profiles/ProfileSync.h) · [Sync session](../../firmware/robot/src/profiles/OfflineSyncSession.cpp)

## What to clear before moving forward

| Decision or dependency | Who should agree | What it unlocks |
|---|---|---|
| **Shared development base** | Firmware and game developers | Confirm which branch will carry new controller and menu work. The profile branch contains the imported Zoom Zoom runner and A7/A8. Git history is still separate, so any merge needs review of common files and the simulator setting. |
| **Two test cards and a setup route** | Firmware, game and card owners | Agree physical patterns that do not overlap instruction or challenge cards. Arrange authorized provisioning for a supervised two-child board. This unlocks A7/B6 hardware acceptance. |
| **Parent/device authorization and ID mapping** | Firmware, app and backend | Agree how the parent claims the robot, how sessions are revoked, and how app IDs map to local numeric IDs. This unlocks live registration, protected uploads and app profile-mismatch handling. |
| **Name display** | App and firmware | Agree which names and scripts the OLED can display and what to do when a name cannot render or fit. |
| **Scoring and pet rules** | Game and firmware | Approve physical scoring thresholds, the pending Zoom Zoom second-star rule, pet reward and decay rules, and checkpoint timing. |
| **Sync and profile lifecycle** | App, backend and firmware | Agree paged messages, cursor persistence, verified cloud receipts and deduplication. Define unlink/reset tombstones, slot reuse, failure recovery and whether every historical playthrough is required. |
| **Physical acceptance evidence** | Firmware and hardware testers | Measure safe stop time, flash write latency, worker stack/heap and recovery at power-loss boundaries. Agree pass limits using the hardware requirements. |

The supervised two-child checkpoint can verify local gameplay and switching before cloud sync is complete. Full regression remains the A8/B8 checkpoint across the integrated mission set and app/backend. [Parallel development checkpoints](PARALLEL_DEVELOPMENT.md#3-join-the-branches-at-three-checkpoints)
