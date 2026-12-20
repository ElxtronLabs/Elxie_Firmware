# Companion product BLE contract — 0.3.0

**Status:** P3 specification for firmware, UI and gameplay review. Product behavior confirmed 2026-12-20. The running firmware still implements the P2 Free Ride contract. Device claim and session authorization must be agreed before any protected P3 operation is enabled on hardware.

[Message registry](messages.json) defines the fields, types and errors. [Valid](../fixtures/valid.json) and [invalid](../fixtures/invalid.json) fixtures describe individual frames. All product messages use the existing newline-delimited UTF-8 JSON envelope. Wire version is `1.1` in the hello payload, with `v: 1` in the envelope. P3 clients require the advertised capabilities for the operation they perform. No legacy product BLE fallback. The binary Blocks protocol and service are outside this contract.

## 1. Link a child profile

1. The parent signs in and connects to an authorized robot. With an unallocated profile card inserted, the app sends `profile.beginLink`. The robot validates the current card and capacity, then returns its `cardId` and an opaque `linkId`. Retrying on the same connection with the same card and pending operation returns the same link. A different pending operation returns `BUSY`. A missing or unreadable card returns `CARD_NOT_PRESENT`.
2. The parent enters the child's name. The backend reserves the stable `profileId` and authorizes the robot/card association. The app sends `profile.link` with the `linkId`, `profileId`, and name. The robot rechecks the authorization, current physical card, association and capacity before writing. A missing or changed card at commit returns `CARD_CHANGED`. An expired uncommitted link returns `LINK_EXPIRED`, and the parent starts a new link. A card already assigned to another child returns `CARD_IN_USE`. A third child returns `PROFILE_LIMIT`.
3. The robot answers success only after the profile ID, name and card association are durably saved. The backend then reconciles the pending association. A repeated commit for the same authorized, already committed link returns the same association, including after reconnect. Reusing that link with a different profile or name is rejected with `INVALID_PROFILE`. No partial link can enable play.

Only a parent-authorized device session can begin or commit a link. The printed card identifies a physical selection. The claim/session contract will define how the device verifies backend authorization and how a pending link is reconciled after a lost reply.

## 2. Get device info and follow the active child

Connect in this order: GATT notifications → `device.hello` → device authorization → `device.getState`. The app shows loading until it has protected state and can reconcile the active profile with its backend records. After hello, a robot advertising `profile.active` includes the `companion` object in the authorized state reply. It contains `robotId`, display `name`, `generation`, `selectionRevision` and nullable `activeProfileId`. Firmware version comes from hello. `robotId` is a stable device identity, independent of the BLE address. An unauthorized client receives `UNAUTHORIZED` for protected state.

The robot restores its last valid physical selection on boot. When a card changes that selection, the robot commits the switch, then promptly emits `profile.changed` on an authorized connection. A repeat insertion for the same child leaves the selection unchanged. The app opens the matching child on connect and shows a switch popup and opens that child when a new selection arrives. A null or unmapped ID shows a selection or link prompt. It never selects the first child by default. Compare `selectionRevision` within the current generation to avoid applying an older state or event after a newer selection. Read state again after reconnect, a detected generation change, or an uncertain event sequence. A generation change invalidates old profile and sync state. The wire event reports the committed selection. The app never commands a physical profile switch.

## 3. Pull both children's mission progress

After device state, the app starts a background `sync.begin` query for the authorized roster. It sends the cached generation and one revision cursor per cached child, or null generation and no cursors for first sync. The robot returns one `syncId`, one pinned `throughRevision`, and a manifest covering both linked children when two exist. Fewer linked children produce fewer entries. Each manifest entry has a profile ID, transfer mode, record count, and current robot-confirmed adventure unlocks. Duplicate cursors and a requested profile outside the authorized roster return `INVALID_PROFILE`. An app may omit an unknown cursor and the robot supplies a snapshot for that child.

- **Delta:** The robot returns changed mission records after that child's cursor through the pinned revision. Each record contains full current robot-confirmed objective marks and best stars for that mission. Repeated changes to the same mission can be represented by its latest record within the cut. A zero-record delta still includes current unlocks.
- **Snapshot:** The robot sends the complete current mission view for that child if the generation differs, the cursor is unavailable or outside retained history, or no cursor was supplied. Replace that child's mission view at the pinned revision rather than merging absent records. Reconcile the authorized roster against the manifest after completing the transfer. An older generation cannot resurrect removed profiles or progress.
- **Pages:** `sync.page` requests one zero-based record by `syncId`, `profileId`, and `index`. The reply echoes all three. Request pages in ascending order within each child. The robot can track completion using one next index per child. An already-served index returns the same record on retry. An out-of-range index returns `INVALID_MESSAGE`, and skipping ahead returns `INVALID_STATE`. Each page and manifest must fit the existing BLE frame budget. The active child can change while paging. Each page and local write stays tied to its manifest's profile ID. A link loss, changed authorization or generation, or expired transfer requires a new `sync.begin`. Staging partial pages never advances the committed cursor.
- **Local completion:** After every record in the manifest has been received and validated, the app durably commits the authorized local view, per-child cursors and any pending cloud uploads, then sends `sync.finish`. The robot accepts it after serving all manifest pages, including a manifest with zero records. A premature finish returns `INVALID_STATE`. Repeating a completed finish on the same connection returns the same success.
- **Cloud completion:** After the backend durably confirms a child's data, the app sends `sync.ackCloud` with that child's ID, generation and confirmed revision. This can be retried on an authorized reconnect. The robot verifies generation, profile and the eligible revision, records acknowledgement monotonically, and never acknowledges progress on local receipt alone. An acknowledgement may advance only through a revision the backend actually confirmed. The claim/session design must define authorization of that confirmation. A successful cloud acknowledgement does not erase authoritative progress.

This operation covers robot-confirmed mission achievements and adventure unlocks. The app displays the explicit completion, another-approach and bonus marks and their best-star total. It does not infer or assign marks. Replays without a new achievement add no award or usage history. Per-child pet and saved program synchronization are separate features.

## 4. Start vital telemetry after successful sync

On a connection advertising `sync.progress` and `telemetry.status`, the robot starts `telemetry.status` automatically after accepting and replying to the first successful `sync.finish`. Success means local completion for the full authorized roster. Cloud acknowledgement may follow when the backend becomes reachable. This also works for a successful empty or up-to-date sync. Failed, abandoned or incomplete sync leaves the stream off. Disconnect clears the connection's status gate. A later manual sync does not interrupt an already-started stream.

Status carries uptime, robot battery, remote link and remote battery freshness using the existing fields and cadence. A missing remote battery value is null. The P3 app sends no status subscription. P3 status subscribe or unsubscribe attempts return `INVALID_STATE` without changing telemetry state. Explicit status subscriptions remain defined for the P2 contract.

## 5. Read sensors during Free Ride

While the Free Ride page is open, the app can subscribe to the `sensors` group. The group stays pending until the app owns the robot's Free Ride control, then sends the defined distance, front obstacles, heading, sudden motion and touch readings with freshness and validity fields. Loss of control stops sensor delivery. Unsubscribe on page exit if the connection is available. The automatic status gate and the sensor group are independent.

## 6. Acquire or release Free Ride control

Use the [existing activity and control operations](FREE_RIDE.md#4-control-ownership). Connecting, changing views and syncing do not acquire control. After explicit confirmation, start Free Ride as needed and request a control session. On exit stop movement and stop queuing drive frames, then release on confirmation. Firmware revokes the session and reports the resulting owner. Disconnect and session expiry also revoke control. A new session and fresh input are required on reentry. Sync must not delay stop processing, and its completion is not a condition of acquiring otherwise authorized Free Ride control.

## 7. Send drive, LED and honk commands

Use the existing [drive](FREE_RIDE.md#5-manual-drive) and [feedback](FREE_RIDE.md#6-feedback) shapes. While eligible, send fresh sequenced two-axis drive frames on the current session. Keep the stop path independent of progress sync. LED color and honk require current Free Ride ownership. A stale session or lost reply never triggers a drive replay.

## Integration acceptance

- Link an unallocated card, change it between detection and commit, retry a lost successful reply, and verify an unauthorized caller cannot read or write a child record.
- Reconnect with B active after A completes 1.1 offline and reboots. Open B, sync both children, and store A's result once under A. Switch cards mid-transfer and drop a selection event. Verify profile attribution and state recovery.
- Interrupt after one child's last page, then reconnect. No status frames appear before successful local commit of the whole roster. The first status follows a successful finish reply, including an empty or no-change transfer. Repeat with the cloud offline and acknowledge when it returns.
- Verify snapshot recovery after journal rollover, stale generations, duplicate requests, and a malformed or oversized frame. Exercise valid and invalid frames in both adapters.
- Verify pending/granted sensor subscriptions, release, stop, disconnect and fresh input after handoff. Run the existing binary Blocks regression checks during integration, with supervised physical checks tracked separately.
