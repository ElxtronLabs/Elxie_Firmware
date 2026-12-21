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
4. At 115200 baud over USB serial, send `fixture-maya-2`. Poll `fixture-status` until it prints revision `9007199254740994`. The flash worker performs the write. An existing transfer remains pinned to its old revision. Begin a new pull and verify only Maya’s stars changed. Repeat the command to verify it does not increment the revision again.
5. Send `fixture-revoke` to close the transfer and require a fresh hello. A repeat test with the initial data needs an approved fresh fixture store. Rebooting deliberately retains the updated data.

## Companion flow on the same fixture build

The fixture now also advertises `profile.active`, `profile.link`, `sync.progress` and
`telemetry.status` when its storage worker is ready. `sync.fixture.v1` remains the
synthetic-device marker. Existing `sync.fixture.*` clients can still read the default
two-child scenario. Use **Settings → Bluetooth profile sync** in the development UI for the companion
flow; the normal family client deliberately rejects fixture devices.

`device.getState` uses the companion object from [messages.json](messages.json), for example:

```json
{
  "activity": "idle",
  "owner": "none",
  "remoteConnected": false,
  "robotBatteryPct": 0,
  "remoteBatteryPct": null,
  "companion": {
    "robotId": "4242001",
    "name": "ELXIE Sync Fixture",
    "generation": "1",
    "selectionRevision": "9007199254740993",
    "activeProfileId": "101"
  }
}
```

The robot battery is a synthetic zero, not a measured value. The fixture reads the head touch input directly. The motor, remote and full
sensor HAL remain inactive. Motion/feedback commands remain denied; sensor
subscriptions are rejected. The normal companion `sync.begin`, `sync.page`,
`sync.finish` and `sync.ackCloud` services operate on the fixture banks. Each page
contains explicit objective marks, best stars and its profile ID. Snapshot cuts stay
pinned across selection changes. Missing mission history falls back to a snapshot;
an up-to-date cursor produces a zero-record delta. `fixture-maya-2` makes one
idempotent synthetic progress update; it does not fabricate a mission journal entry.

No status stream starts until successful companion `sync.finish`, including an empty
roster. Its reply precedes status delivery. Disconnect/revocation clears that gate.
Legacy `sync.fixture.ackLocal` does not open the companion status gate.

With two linked children, tap the robot’s head to switch to the other child.
Release the touch sensor before tapping again. Each tap uses the same durable
selection and `profile.changed` path as a virtual card insertion. With fewer
than two linked children, use the serial commands below to test linking.

At 115200 baud send one command per line:

| USB serial command | Effect |
|---|---|
| `fixture-card-12` | Insert virtual Owl card; select its child if already linked. |
| `fixture-card-13` | Insert virtual Turtle card; select its child if already linked. |
| `fixture-card-31` | Insert an unallocated test card, useful for the two-child limit. |
| `fixture-card-none` | Empty reader; retain the last committed selection. |
| `fixture-card-unreadable` | Unreadable reader; no usable card for linking. |
| `fixture-maya-2` | Advance the seeded Maya record once, including explicit marks. |
| `fixture-status` | Inspect committed fixture state. |
| `fixture-revoke` | Revoke transfers and require a fresh hello. |

A linked insertion saves selection before `profile.changed` is sent. Repeating the
same child does not advance the revision or emit another selection event. Inserting
an unallocated card does not select anything. The first successful link selects its
child; a second successful link retains the first selection until another insertion.
A failed selection/link save cannot emit a successful selection event.

### Link test configurations

The default two-child seed is already at capacity. Set the compile-time
`ELXIE_FIXTURE_PROFILE_COUNT` to `0` or `1` to test enrollment on the **same**
`esp32s3_sync_fixture` environment. Each configuration has its own banks and generation:

| Initial count | Directory | Generation | Seed |
|---|---|---|---|
| `2` (default) | `/ffat/sync-fixture` | `1` | Maya101/card12 and Arun202/card13; Maya selected. |
| `0` | `/ffat/sync-fixture-empty` | `2` | Empty roster, null selection. |
| `1` | `/ffat/sync-fixture-one` | `3` | Maya101/card12 selected. |

For example, build the empty configuration without flashing:

```sh
PLATFORMIO_BUILD_SRC_FLAGS=-DELXIE_FIXTURE_PROFILE_COUNT=0 pio run -d firmware/robot -e esp32s3_sync_fixture
```

Unset that variable to return to the default configuration. Existing banks are
preserved, not reseeded on reboot. Switching configurations does not reset a used
scenario. Known older seeded records are durably upgraded to include their specified
objective marks before companion state becomes available.

1. Connect using the isolated Bluetooth profile sync screen. It uses companion sync
   automatically when these capabilities are present, saves the complete roster in
   `elxie_companion_fixture_v1` partitioned by generation, then sends `sync.finish`.
2. With the empty configuration, send `fixture-card-12`. Choose **Read virtual card**,
   enter fictional ID `101` and name `Maya`, then **Save fictional child link**.
   The screen uses `profile.beginLink` and `profile.link`; the first committed child
   becomes active. Newly linked children begin with no earned progress.
3. Send `fixture-card-13` and link fictional child202/Arun. The first child remains
   selected. Send `fixture-card-13` again to select Arun; confirm the active-child
   display updates. Repeat the command and confirm the revision does not change.
4. Read a virtual card, change or remove it before saving, and confirm `CARD_CHANGED`.
   Test empty/unreadable `CARD_NOT_PRESENT`, linked `CARD_IN_USE`, and card31 at capacity
   `PROFILE_LIMIT`. A different card cannot replace a live pending link (`BUSY`); reconnect or wait for expiry to start another. A lost committed reply can be retried with the same link/profile/name
   after reconnect; an uncommitted link expires on disconnect or after five minutes.
5. Pull both children, change cards mid-transfer, disconnect and retry, then reboot
   and confirm that linked children and selection restore from storage.

Fixture progress never enters the normal mission cache, real child records or a cloud
upload queue. The screen does not send `sync.ackCloud`; that operation is available for
synthetic protocol tests only. It must not be interpreted as actual backend confirmation.

The production parent/device authorization, backend-approved identity associations,
cloud-confirmation authorization and child-ID mapping remain unimplemented here.
This is a read-only-hardware lab fixture, not proof of production access control.
When the reader is available, real reader events can replace virtual input while
retaining the same profile/link/sync services and wire shape. Hardware calibration,
physical selection safety and authorized production integration still need acceptance.
