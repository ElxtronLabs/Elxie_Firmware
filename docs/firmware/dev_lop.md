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
