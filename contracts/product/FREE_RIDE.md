# Free Ride contract — 0.2.0

Status: 0.1.0 was **reviewed and accepted by the UI developer (2026-12-18)**. 0.2.0 adds only telemetry freshness and validity fields (§7, below); the firmware developer verified them in the app on a robot (2026-12-19). Implements `docs/PROTOCOLS.md` §3–§8 for Free Ride. Field lists, ranges and error sets are in `messages.json`; this file gives the behaviour. Timings are starting targets, **not validated safety limits** (ARCHITECTURE §5).

## 1. Transport and framing

- BLE GATT, existing Nordic UART-style service, UTF-8 JSON, one object per `\n` frame (PROTOCOLS §2, §5).
- Envelope: `{"v":1,"type":…,"id":…,"name":…,"data":{…}}`. `type` is `cmd`, `query`, `res`, `event` or `stream`. `id` is required on `cmd`, `query` and `res`, and a `res` echoes its request `id`. Error replies: `{"ok":false,"error":{"code":…,"retryable":…}}`.
- Frames from the app are at most **512 bytes**. A longer frame is discarded up to the next `\n` and gets no reply. A malformed or unknown frame is rejected safely; it gets `INVALID_MESSAGE` or `UNKNOWN_COMMAND` only when an `id` can be read.
- Receivers ignore unknown fields inside `data`. Missing or invalid known fields are an error. Unknown `name`s are never executed.
- This envelope **replaces** the legacy `input`, `move`, `stop`, `command`, `hello`, `ping`, `telemetry`, `state` and `response` messages. `pair_remote`, `cancel_pair_remote`, `unpair_remote` and `device_info_request` stay legacy until P3.
- Command acceptance is not completion. Motion is never retried or replayed after an uncertain outcome; the app queries `device.getState`.

Robot behaviour for framing (implemented in P2.2 and P2.3; these follow from the rules above, they add no message):

- A frame is **exactly one JSON object**. Anything after its closing brace except whitespace (a second object, stray bytes) makes the frame invalid, and it is dropped.
- The robot answers a `cmd` or `query` only if it has a readable `id` of 1–64 characters. Invalid `stream` frames, frames with no usable `id`, and non-JSON get no reply. `res` and `event` frames from the app are ignored. *(The 64-character limit is not in 0.1.0; to be added in a later patch version once the UI developer agrees.)*
- Receive: up to 6 complete frames wait for the main loop; a seventh is dropped and counted. The robot reads them in order and never reads a frame it received cut off.
- Send: whole frames, never interleaved. Responses and events are kept in order (6 waiting at most). Telemetry keeps only the latest frame per group, so an unsent older sample is replaced and never queued up. A robot frame is at most 512 bytes including the closing newline.
- Notifications are at most 150 bytes, and fewer when the negotiated MTU is smaller (MTU − 3). They go out one at a time, about 15 ms apart.

## 2. Handshake

`device.hello` carries the client's protocol `major.minor`. The robot answers with its own, its firmware version and its capabilities. A different **major** returns `VERSION_MISMATCH`, and the connection then serves nothing but `device.hello`. Capabilities describe what the firmware supports, not what is unlocked. All other operations except `control.stop` are rejected with `INVALID_STATE` until a successful hello; stop is always honoured. `device.getState` returns activity, owner, remote link and battery percentages.

Authorization (claiming, sessions, profiles) arrives in P3. Until then there is **no authentication**: this draft must not ship to children's devices without it.

## 3. Activity

`activity.startFreeRide` selects Free Ride. From idle it leaves the motors stopped and grants no motion. Repeating it, or sending it when the remote already started Free Ride, is acknowledged with the current mode. During a game, Blocks or pairing it returns `BUSY`. The robot reports activity changes with `device.stateChanged`.

Only the client that started Free Ride can stop it explicitly. `activity.stopFreeRide` returns the robot to `idle` when the app started Free Ride and does not own control; if the remote started it locally the app gets `CONTROL_DENIED`, and the remote stops it through its own menu. While the app owns control it returns `INVALID_STATE`; use `control.release`, which also returns to idle. When the app takes control of a Free Ride the remote started, current motion stops and the robot waits for app input.

Connecting over BLE, opening the control panel and navigation never change the activity. The remote and its local menu work as usual while the app is connected, except while the app owns control (§4).

## 4. Control ownership

Manual motion has exactly one owner: `remote`, `app` or `none`. **The app is connected only to sync and display by default; the remote stays the owner.**

| Step | Behaviour |
|---|---|
| Explicit request | The app asks the parent to confirm: "The control of the robot will now be owned by the app and the remote will become inactive." Only after confirmation does it send `activity.startFreeRide` (if needed) then `control.acquire`. |
| `control.acquire` | Needs activity `freeRide`, otherwise `INVALID_STATE`. Refused with `BUSY` while a Blocks program or pairing runs, `SAFETY_RESTRICTED` while a safety restriction applies. Motors stop, the remote becomes inactive (its input is ignored, not queued), the reply carries a new `sessionId`, `leaseMs`, `sessionIdleMs` and `previousOwner`. Repeating it while the app already owns control returns the same session. `control.ownerChanged` is emitted. |
| Remote while app owns | Remote input, including a late connect, never takes control. The remote stays inactive until the app releases or the session ends. |
| `control.release` | Sent after the parent confirms: "The app is leaving the robot's control and the remote will now take the ownership." Motors stop, the session is revoked, the robot returns to `idle` and the owner becomes `remote` (or `none` if no remote is connected). The remote works normally again, but must show a centred stick and then a fresh movement input before it can drive. |
| Session ends without release | App disconnect or session idle timeout (`sessionIdleMs`, default 10 s, with no valid `control.drive` or `control.stop`). Motors stop and the robot returns to `idle`. The owner returns as for `release`, with `ownerChanged` reason `disconnected` or `sessionExpired`. The robot never resumes motion. |
| Reboot | The session is gone. |

The remote has no stop override while the app owns control (its input is ignored). Head touch and `control.stop` stop motion regardless of owner. Safety stops and collision limits in the robot always apply and are not exposed as commands.

## 5. Manual drive

`control.drive` is a `stream` message from the app: no per-frame reply.

- `x`, `y` are integers **−1000..+1000**, `+y` forward, `+x` right (the same convention as the existing joystick mixing). No raw PWM. The firmware owns mixing, dead zone, speed scaling, straight-line hold and obstacle limits.
- `seq` is 0..65535. A frame is accepted only if `sessionId` is the current session and `(seq − lastSeq) mod 65536` is in 1..32767. The first frame of a session is accepted with any `seq`. Duplicates, older frames and frames for an old session are dropped. The first valid frame after a session starts or a handoff begins motion.
- Each valid frame renews the **motion lease**: 300 ms (candidate, app). When it expires the motors stop and `control.stopped` (`leaseExpired`) is sent. The session stays; a later valid frame drives again. The app should send frames every 50–100 ms while the stick is held, and must send frames, neutral ones (`x=0,y=0`) if idle, at least once per `sessionIdleMs` to keep the session. `sessionIdleMs` is a firmware setting (`BoardConfig.h`) reported in the `control.acquire` reply, so the app follows it instead of hard-coding it.
- `x=0,y=0` stops motion and keeps the session. No frames queued before a stop, handoff or reconnect may move the robot afterwards.
- `control.stop` stops motion at once and is allowed for any connected client, owner or not; it keeps the session.

## 6. Feedback

`feedback.honk` (`durationMs` 50–1000, default 200) and `feedback.setLedColor` (`r,g,b` 0–255) are accepted only from the app that currently owns control and only in Free Ride, otherwise `CONTROL_DENIED` or `INVALID_STATE`. The firmware picks the tone.

## 7. Telemetry

Groups are subscribed with `telemetry.subscribe` and dropped on disconnect. The reply says which groups are `granted` now and which are `pending`.

| Group | Content | Available | Target rate (not validated) |
|---|---|---|---|
| `status` | Robot and remote battery percent, remote link, uptime | Always, to any subscriber | 1 Hz |
| `sensors` | Front distance, front obstacle flags, heading, sudden motion, touch | **Only while the app owns control**; `pending` otherwise | 5 Hz |

When the app acquires control, pending groups start. When it loses or releases control, `sensors` stops at once and becomes pending again. Every stream frame carries `seq` (0..65535, wraps) and the robot `uptimeMs`. Missing readings are `null` with a validity flag: `distanceValid` false means no echo, not zero. `headingValid` is false when the magnetometer is absent. Stale telemetry is dropped, never queued. Battery is percent only (volts are not in this contract).

Freshness and validity (0.2.0, additive): `telemetry.status` carries `remoteBatteryAgeMs`, the age of the remote's last battery report (null when there is none, and `remoteBatteryPct` is then null too; a report older than 10 s is dropped). `telemetry.sensors` carries `sampleAgeMs`, how old the readings are when sent (about one loop pass normally; a large value means the sensors are not being read, and the app must treat the values as stale) and `motionValid` (false: no motion sensor, so `suddenMotion` means nothing). Both sensor fields are always present. Telemetry is sent only on the group's own period and only while subscribed; nothing is sent on a fixed timer to every client. The remaining validity limits are in the known gaps: the heading is only reported valid when the magnetometer is present, not when a single read fails.

## 8. Events

`device.stateChanged` (activity), `control.ownerChanged` (`owner`, `reason`, `sessionId` when the app owns), `control.stopped` (`reason`). Events report the actual state, not what the app asked for.

## 9. Robot behaviour required by this contract

1. All motion for Free Ride goes through one motion gate with a lease and a safe stop. Blocks programs are **outside this gate in P2** (known gap, see §12).
2. BLE no longer outranks the remote by default; ownership is the table in §4.
3. An obstacle in front removes forward motion for any owner (existing behaviour).
4. Loss of the remote while the remote owns, or of the app while it owns, stops motion.

## 10. Connect-time sync (requirement, not yet specified)

After the initial robot and profile setup, every connection sequence is: hello → state snapshot → **sync** → ready (PROTOCOLS §3, §9). On each connect the robot's records that the app has not yet confirmed (missions and their progress) are made available to the app, which pulls and acknowledges them. The robot stays authoritative and marks a record synced only on the app's confirmation of cloud persistence, not on receipt, so unconfirmed records are offered again on the next connect. Sync traffic is bounded and must never delay `control.stop`, drive frames or the lease. Free Ride works whether or not the sync has finished. The `sync` messages are not part of 0.1: they are defined with profiles and persistent mission storage (P3), when the robot has records to sync.

## 11. Implementation status

| Step | What | Where | State |
|---|---|---|---|
| P1 | Obsolete games, game BLE messages, card-slot sensor reads removed; Games menu kept as a placeholder | `main` | merged |
| P2.0 | This contract | `main` | merged |
| P2.1 | Motion gate: owner, lease, session and sequence rules, forward-block limit; Free Ride drives through it | branch `feature/p2-motion-gate` | host-tested, not merged |
| P2.2 | Bounded BLE receive queue, non-blocking paced transmit | branch `feature/p2-transport` | host-tested, not merged |
| P2.3 | Protocol engine for every message in `messages.json` | branch `feature/p2-router` | host-tested, not connected to the robot |
| P2.5 | Telemetry freshness and validity fields (contract 0.2.0), no fixed-rate broadcast left | branch `feature/p2-integration` | host-tested; telemetry shown in the app on a robot (2026-12-19) |
| P2.4 | Real robot `Api` (`RobotApi`), remote stays owner and the app takes control only on request, session timeout on, head touch stops, legacy handlers removed | `main` | builds; ownership and rules host-tested; connect, Free Ride drive, remote connecting while the app owns control and head-touch stop verified on a robot by the firmware developer (2026-12-19) |

Once P2.4 is merged the robot speaks this contract instead of the legacy Free Ride messages. Hardware verification so far is the list above; stop latency, braking distance, lease expiry timing, session timeout and MTU behaviour are not measured. The wiring in `RobotController` and `RobotApi` is covered by the build only, the ownership and allow/deny rules by `test_host/control`.

P2.4 behaviour worth knowing: app drive uses the lease `MOTION_APP_LEASE_MS` (300 ms) and `MOTION_SESSION_IDLE_MS` (10 s) from `BoardConfig.h`; head touch during Free Ride stops motion (`control.stopped` `stop`); a Free Ride the app started survives the remote connecting or leaving, one the remote started ends when the remote is lost; the remote's menu cannot end a Free Ride the app started; starting Blocks or pairing ends app control (`ownerChanged` `released`); the remote screen shows "Free Ride" while any client runs it. `SAFETY_RESTRICTED` is never returned yet (no restriction state exists). No dead zone is applied to app x/y beyond the existing mixing.

## 12. Decisions, known gaps and open questions

Decided by the firmware developer on 2026-12-18; recorded in `PROTOCOLS.md` §7 and `ARCHITECTURE.md` §5 (workspace `docs/`, not in a Git repository):

- **A-1.** Approved text: the remote takes over app driving when it connects, and app drive is eligible only while the remote is disconnected. This contract: the **app may take control from a connected remote after explicit parent confirmation**, and a remote connecting later does not take it back.
- **A-2.** `PROTOCOLS.md` §7: the local menu is disabled and the remote cannot navigate while the app is connected. This contract: **nothing changes** except while the app owns control; the connected app only syncs and the remote navigates and plays as usual.
- **A-3.** Leaving Free Ride from the app (`control.release`, session end) returns the robot to `idle`.
- **A-4.** The remote has no stop override while the app owns control.
- **A-5.** Only the client that started Free Ride can stop it explicitly. Taking control stops all current motion.
- **A-6.** Connect-time sync is pulled by the app after the handshake.

Known gaps:

- Blocks programs bypass the motion gate in P2 (the Blocks maintainer owns `blocks/motors.cpp`).
- The USB diagnostics (`rcdebug`, `yawtest`, `drivetest`, `dirtest`) still drive the motors directly. They run only over USB with the robot idle.
- A full receive queue drops the newest frame, so a stop frame sent in a flood could be lost; the lease and the session timeout are the backstop.
- Until the MTU is reported the transmit chunk stays at the old fixed 150 bytes; it shrinks once the MTU is known. Check on a real phone that the MTU callback fires.
- No authentication or authorization yet (P3). `device.getState` and control are open to any BLE client.
- Lease, session timeout, rates and the 512-byte limit are unmeasured targets. Stop latency and braking distance must be measured on hardware.
- Connect-time sync is a requirement only (§10).

Open questions: none.
