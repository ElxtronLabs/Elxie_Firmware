# ELXIE profile system test report and acceptance plan

Baseline `feat/profile-storage` at `df68c8e`. See the [implementation report](PROFILE_SYSTEM_REPORT.md) for the flow and open decisions. This report separates observed host evidence from tests that still need a robot or the authorized app/backend.

## Verification recorded

| Check | Result on this baseline | What it establishes |
|---|---|---|
| Profiles, storage, mission ports and real mission runner | **Passed in the report review** | Host validation of profile rules, file-backed storage recovery, durable Zoom Zoom results, isolation and sync behavior. |
| Cards, motion, control, transport and product protocol | **Passed in the report review** | Reader and control regressions, motion-gate behavior, bounded transport and existing protocol fixtures. |
| Normal and simulated-profile ESP32-S3 builds | **Passed during A8 implementation** | Target compilation and linking. The simulator build has RAM-only progress. |
| ESP8266 remote and Blocks baseline | **Passed during A4 integration** | Earlier regression evidence. Repeat on the final combined candidate. |
| Blocks editor sync | **Known open mismatch** | A prior check reported a difference in the sibling app’s `js/compiler.js`. Coordinate with the app owner before editing it or signing off the combined baseline. |
| Physical robot acceptance, hardware faults and app/backend | **Pending** | No board movement, power-loss recovery, live enrollment or cloud sync is certified by this report. |

The host rerun used AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled in the sandbox. The scripts can run with their defaults on a normal development machine.

## What can run now

From the firmware repository root, use the existing test runners. The product protocol host test needs ArduinoJson from the robot build.

```sh
pio run -d firmware/robot -e esp32s3_dev -e esp32s3_sim_profiles
pio run -d firmware/remote

for suite in profiles storage mission_contract missions cards motion control transport protocol; do
  bash "firmware/robot/test_host/$suite/run.sh" || exit 1
done

node contracts/tools/check-fixtures.mjs
(cd blocks && npm test)
python3 blocks/tools/gen_opcodes.py --check
node tools/sync-blocks-editor.mjs --check
```

Use `~/.platformio/penv/bin/pio` if PlatformIO is outside PATH. In a tracing sandbox where LeakSanitizer cannot run, rerun with `ASAN_OPTIONS=detect_leaks=0` and record the setting. Use the normal build for storage and switching acceptance. The simulator can exercise mission feedback on approved hardware before app setup is available, but it cannot prove durable profile behavior.

## Cases by implementation section

| ID | Run where | Procedure and pass criteria | Status |
|---|---|---|---|
| **A1.1 — Two children** | Host | Create Maya and Arun. Give them different progress and program slot references. Reject a duplicate ID, duplicate card, invalid name and third child. Select Maya → Arun → Maya. Each selection exposes its own saved records. | Passed |
| **A2.1 — Mount and provisioning** | Supervised bench, with disposable or backed-up flash | Boot a blank board, a board with existing Blocks saves and a board with a prepared mount failure. Verify the ordinary boot never formats. Factory provisioning should succeed on the verified erased partition and refuse programmed flash. Recheck the original settings, calibrations and saved programs. | Pending factory procedure and bench |
| **A2.2 — Legacy save replacement** | Bench or controlled storage fixture | Replace a legacy save and interrupt the replacement at its staged write or rename boundary. The last valid copy must remain readable. A successful delete must not reveal its backup. | Pending on board |
| **A3.1 — Faults and compatibility** | Host | Interrupt marker, body or readback operations. Reopen valid old-format banks, and inject missing or corrupt committed data. Expect the last complete state, the newly verified state, or explicit recovery. Ensure reboot does not reuse reserved attempt IDs. | Passed host fault and current-format coverage. Earlier migration checks recorded in the development log |
| **A3.2 — Flash power loss and full storage** | Supervised bench, with prepared fixtures | Interrupt a save at recorded write phases with motion disabled. Add a near-full filesystem case. Verify that both children remain consistent or the robot enters recovery without formatting. Compare program and profile contents with the fixture. | Pending board fault test |
| **A4.1 — Zoom Zoom save** | Host | Drive the runner with scripted forward, back, left, right and stop observations. Delay save confirmation, repeat an attempt submission, reopen storage and replay at a lower score. Expect one receipt, one success notification after durability, and the best result unchanged by a lower replay. | Passed |
| **A4.2 — Zoom Zoom in motion** | Supervised robot and remote | Check real movement evidence and spin separately. Interrupt a run by remote loss, head touch, takeover or a forward obstacle. Verify stopping and that an interrupted action does not count as a completed result. Measure observed timings against agreed limits. | Pending board and scoring review |
| **A5.1 — Per-child programs** | Host and supervised board | Save different executables in both children’s slot 0. Reopen, list and compare bytes. Reject an inactive child, invalid VM data and an oversized image. Interrupt a replacement and confirm both prior programs remain usable. Delete one child’s program and verify the other stays intact. On the board confirm that the local launcher shows the correct child’s list and checks the Licence. | Passed host storage cases. Launcher and authorized uploads pending |
| **A5.2 — Pet checkpoints** | Host and later board regression | Update one child’s score several times before a checkpoint. Inject a failed save and retry. Reopen and verify the other score did not change. Switch with a dirty score and verify its checkpoint belongs to the old child. Real animation-to-score and decay checks follow approval of those rules. | Passed host storage and switch cases. Live scoring pending |
| **A6.1 — Registration transaction** | Host | Provision empty banks using the trusted fixture. Arm with an empty slot, reject an instruction or duplicate card, capture a supported test pattern, and reboot before confirmation. Confirm the same link twice. Expect one greeting event, no third registration, and a second-child greeting that preserves the first active child. | Passed |
| **A6.2 — Real app registration and OLED** | Authorized app/backend and supervised robot | Register both children with known names and approved cards. Retry after a lost reply, try with an unauthorized session, and try an occupied or invalid card. Verify no premature greeting, one greeting per successful link, and readable short and long names. | Blocked on app contract and card map |
| **A7.1 — Local switch and boot** | Host and supervised robot | With two linked children, switch on a different card, reinsert the active card, reboot empty, and reboot with the other card inserted. The active card is a no-op. On boot restore silently when empty. When a selection commits, show the new name and verify no stale motion or program state comes back. | Host storage, reader and motion-gate checks passed. Board rehearsal pending |
| **A7.2 — Switch under load** | Host fault injection and supervised board | Insert the other child’s card during movement, during a VM run and during a submitted mission save. Verify stop and revocation first. The submitted result settles for the original child with no feedback for the new one. Force a definite selection failure and an uncertain result separately. Expect no new greeting while unresolved. Release buttons and center the stick before permitting fresh input. | Host storage and motion checks passed. Full physical sequence pending |
| **A8.1 — Offline sync core** | Host | Replay a delta, skip a page, interrupt a transfer, write between pages and roll the journal past its retained window. Check a frozen snapshot, no acknowledgement for incomplete delivery, retryable responses and snapshot fallback on gaps. Reject a cursor from a prior generation. Verify local receipt does not advance the cloud watermark, and verified cloud acknowledgement survives reboot without deleting progress. | Passed |
| **A8.2 — App, cloud and deletion** | Authorized Android app, backend and board | Play offline with both children and reboot. Reconnect twice and confirm one backend result per attempt and correct attribution. Verify local app persistence precedes local acknowledgement and that only verified backend persistence advances the robot’s cloud watermark. Unlink or reset, reuse a slot and replay a stale upload. No deleted data may return. | Blocked on authorized sync and unlink/reset lifecycle |

## Proposed supervised two-child run

Use a test robot and remote, a backup of any existing saves, known-good flash and a supervised setup approved for motion. Use only the team’s authorized way of provisioning two linked test profiles. The current mobile app cannot create them through the legacy BLE channel. Do not use a production child’s data for fault injection. Hardware flashing, motion and power-cut testing require explicit authorization under the firmware project instructions.

1. Record the build commit and environment. Verify the active profile and the expected card patterns. Start with two children whose program names and progress differ.
2. Disconnect the phone and internet. Finish Zoom Zoom as Maya, wait for the celebration and reboot empty. Expect Maya to be restored silently with her committed result.
3. Insert Arun’s card. Verify that no previous movement resumes, then check his greeting and distinct progress and program list. Run the same mission for Arun and reboot again.
4. Repeat while the robot is moving and while a result is being saved. Confirm safe stop and old-child result attribution. Verify that a held stick or queued command cannot restart the robot after the switch.
5. Repeat the storage-failure cases on the disposable or backed-up fixture. Record the power-cut phase, selected child after boot and whether the unit successfully restored or entered recovery.
6. Once the authorized app path is available, add the A6.2 and A8.2 cases. Close the two-child checkpoint only once the local card and recovery sequence is verified on hardware. Full app and mission regression is a separate checkpoint.

### Record for each run

| Field | Record |
|---|---|
| Test and build | Case ID, Git commit, build environment, robot and remote revision, tester and date |
| Setup | Store state, test profile IDs, card patterns, app/backend environment if used, and fault phase |
| State before and after | Active profile, each child’s progress and program references, device revision and cloud watermark where relevant |
| Observed timing | Input-to-stop time, storage commit duration, time to greeting, and recovery time if tested |
| Result | Pass, fail, blocked or not run. Attach relevant logs, measurements and screenshots. Record a follow-up owner for failures. |

## Go/no-go decisions

| Gate | Clear before proceeding |
|---|---|
| **Run local hardware checkpoint** | Agree a shared firmware candidate, authorized test provisioning, two approved card patterns and the supervised bench setup. Agree the stop-time acceptance limit before judging motion tests. |
| **Run registration and protected program tests from the app** | Approve the parent/device session and identity mapping, backend link response, and OLED name compatibility. Keep fixture outcomes separate from live account results. |
| **Run end-to-end sync and deletion tests** | Agree page shapes, cursor handling, verified cloud receipt rules, backend deduplication, unlink tombstones and reset-generation behavior. Decide how much historical play data must survive journal eviction. |
| **Close the combined regression** | Clear the editor sync discrepancy with the UI owner, repeat the current full baseline, run the supported missions for both children, and record physical flash, heap and motion measurements. |

The [two-developer guide](PARALLEL_DEVELOPMENT.md) has the joining points. The [A8 handoff](PROFILE_STORAGE_BASELINE.md#a8-handoff-to-the-app-and-backend) describes the firmware interface the app and backend will consume.
