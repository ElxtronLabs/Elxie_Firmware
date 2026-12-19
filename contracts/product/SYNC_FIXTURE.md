# Cardless Bluetooth sync fixture

Fixture contract **0.1.0** uses the existing product envelope `v: 1` and product handshake. The contract applies only to `esp32s3_sync_fixture`. It is available when the robot's `device.hello` response advertises `sync.fixture.v1`. The normal firmware excludes these operations. [Example frames](sync-fixture-0.1.0.frames.json)

## Connect and pull

Use the existing Nordic UART service and newline-delimited UTF-8 JSON. The exact advertising name is **ELXIE Sync Fixture**. A robot response is at most 512 bytes including its final newline. Collect BLE notification fragments until the newline before parsing. The fixture exposes no Blocks BLE service and does not initialize the motors or remote control.

| Operation | Envelope type | Request data | Successful response data |
|---|---|---|---|
| `device.hello` | `cmd` | The existing product client and protocol objects | The normal product handshake fields, with `sync.fixture.v1` as the fixture capability when storage is ready |
| `sync.fixture.begin` | `query` | Empty object | `robotId`, `generation`, `revision`, `transferId`, `pageCount`, `activeProfileId` |
| `sync.fixture.page` | `query` | `transferId` and zero-based numeric `index` | `robotId`, `generation`, `revision`, `transferId`, `index`, and `profile` with `id`, `stars`, and `petScore` |
| `sync.fixture.ackLocal` | `cmd` | `transferId` | `robotId`, `generation`, `revision`, `transferId`, `accepted: true` |

Robot ID, generation, revision, transfer ID and profile IDs are unsigned decimal strings. `activeProfileId` also allows JSON null. Fixture robot ID is `"4242001"`, generation is `"1"`, Maya is `"101"` and Arun is `"202"`. Map those two IDs to fictional names in the UI. Pages contain no names or card patterns. Each page contains one profile. It reports the fixture's Zoom Zoom best stars and pet score.

Begin creates a pinned full snapshot with two pages. Fetch pages in ascending order. A page already served may be requested again. A later write cannot change a pinned page. A new begin replaces the previous transfer. Its ID is opaque to the app. A new hello, disconnect, USB revocation, or 30 seconds without a successful transfer operation invalidates the transfer. Reconnect with a fresh hello after disconnect or revocation. After expiry, begin again. Treat transfer IDs as scoped to the current connection and robot boot.

After receiving all pages, validate the identity, page indices and revision. Persist both profiles and the new cursor in one IndexedDB transaction. Send `ackLocal` only after that transaction succeeds. Repeating the acknowledgement is safe while the transfer is valid. The robot does not verify IndexedDB itself. Local receipt does not change flash, the cloud watermark or the journal.

| Error | Meaning |
|---|---|
| `INVALID_MESSAGE` | Wrong envelope type or request fields, or page index out of range. |
| `INVALID_STATE` | Hello missing, storage unavailable, requesting a page out of order, or acknowledging before all pages were served. |
| `SESSION_EXPIRED` | Transfer expired or its ID no longer matches. |
| `UNKNOWN_COMMAND` | Fixture operations are unavailable on this firmware image. |
| `CONTROL_DENIED` | A control command was sent to the read-only fixture build. |

Errors use the existing `ok: false` product response envelope. Keep the last complete local snapshot if any page fails. Begin a new transfer for recovery. Do not mix the fixture cache with real profiles or upload fixture results to the backend.

## Bench procedure

Build with `pio run -d firmware/robot -e esp32s3_sync_fixture`. Flash only an authorized lab board. The fixture reuses onboard FFat, writes its banks under `/ffat/sync-fixture` and never opens the normal profile directory. On a truly erased partition, the fixture may initialize FFat after verifying that every byte is erased. It preserves existing mounted storage and never formats a nonblank partition to recover from errors. It seeds only an empty fixture store. A corrupt or unexpected store leaves the capability disabled.

1. Connect and read both profiles. Expect Maya active, Maya at 1 star / pet score 17 and Arun at 3 stars / pet score 63. The initial revision is `"9007199254740993"`.
2. Reboot and reconnect. Expect the same values and revision.
3. Interrupt a pull after page zero by disconnecting or waiting for expiry. Verify the app preserves its last complete snapshot and restarts without combining pages from different transfers.
4. At 115200 baud over USB serial, send `fixture-maya-2`. Poll `fixture-status` until it prints revision `9007199254740994`, Maya 2 and Arun 3. The flash worker performs the write. An existing transfer remains pinned to its old revision. Begin a new pull and verify only Maya’s stars changed. Repeat the command to verify it does not increment the revision again.
5. Send `fixture-revoke` to close the transfer and require a fresh hello. A repeat test with the initial data needs an approved fresh fixture store. Rebooting deliberately retains the updated data.

## Physical card registration handoff

These are proposed states for review. The fixture has no enrollment operations, and the current production Bluetooth contract does not authorize registration.

| State | What firmware can report after the authorized adapter is connected |
|---|---|
| Waiting for card | An authorized request reserved a slot and is waiting for a fresh insertion into an empty reader. An Owl or Turtle selection alone cannot create a link. |
| Pending confirmation | The robot has stored a pending link ID, numeric child ID and observed pattern. A reconnect can query this status. |
| Committed | The exact robot, generation, child, transaction and card association was confirmed by a trusted backend adapter and written by the robot. Return the binding and active profile ID or null. A retry returns the existing binding and no new greeting. |
| Rejected or recovery required | The proposed binding was invalid, conflicted or could not be confirmed from storage. The UI keeps the status pending or shows the error. |

Use decimal strings for 64-bit link transaction IDs. Agree the app child UUID–to–numeric ID mapping, slot numbering, production Owl/Turtle patterns, and display name byte and glyph limits before freezing the wire messages. The first confirmed link selects its child. A second confirmed link leaves the first selected. The production card mask defaults to empty until reviewed patterns are supplied.
