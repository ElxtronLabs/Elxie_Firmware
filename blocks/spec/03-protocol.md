# 03 — App ↔ robot protocol (v1.1)

v1.1 adds per-child saved programs on the Home firmware (sections *Access*, *Active child* and *Slots*). Everything not mentioned there is unchanged from v1. Firmware that sets no feature flags (INFO byte 62 = 0) behaves as v1.

Same frames over **BLE** and **USB serial**. Reference client: `tools/elxie_cli.py`. Firmware: `firmware/main/link/`.

## BLE GATT

| | UUID | Properties |
|---|---|---|
| Service | `8d3a0001-5e1c-4a8e-9b2d-e1a1e0c0de01` | advertised; device name `Elxie-XXXX` |
| RX (app → robot) | `8d3a0002-5e1c-4a8e-9b2d-e1a1e0c0de01` | write, write-without-response |
| TX (robot → app) | `8d3a0003-5e1c-4a8e-9b2d-e1a1e0c0de01` | notify |

Both directions are **byte streams**: a frame may be split across several writes/notifications, and one write may hold several frames. Always feed bytes through a resynchronizing parser. The robot requests MTU 247.

USB serial: 115200 baud. The serial channel switches to binary mode after the first valid frame; before that only log text appears. Parsers must skip non-frame bytes.

## Frame

```
A5 5A | type u8 | len u16 LE | payload[len] | crc16 u16 LE
crc16 = CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over type, len and payload
max payload 512 bytes
```

## Commands (app → robot)

| Type | Name | Payload | Reply |
|---|---|---|---|
| 0x01 | HELLO | — | INFO |
| 0x02 | PING | any | PONG (echo) |
| 0x10 | UPLOAD_BEGIN | slot u8, total u16, crc32 u32, *optional* scope u16 | ACK |
| 0x11 | UPLOAD_CHUNK | offset u16, data… | ACK value = bytes received so far |
| 0x12 | UPLOAD_END | — | ACK (validated + saved) or NAK(load error); with scoped programs the ACK follows the save |
| 0x13 | RUN | slot u8, *optional* scope u16 | ACK / NAK |
| 0x14 | STOP | — | ACK |
| 0x15 | LIST | — | SLOTS (ends with scope u16 when programs are scoped) |
| 0x16 | DELETE | slot u8, *optional* scope u16 | ACK |
| 0x17 | SET_AUTORUN | slot u8 (0xFF = none) | ACK (NAK `BAD_ARGS` when programs are scoped) |
| 0x18 | CLOSE | — | ACK. The editor closed: the robot stops streaming and a program, leaves Blocks mode and returns to its menu. Ignored while the robot's own menu or an adventure owns Blocks mode. Allowed on any link. |
| 0x20 | TELEMETRY | period_ms u16 (0 = off, min 50) | ACK, then TELEMETRY_DATA |
| 0x21 | TRACE | on u8 | ACK, then TRACE_DATA every 100 ms while running |
| 0x30 | CALIBRATE | 1 = start line calibration, 2 = finish + save, 3 = gyro, 4 = compass (robot spins by itself for 6 s, then saves) | ACK |

**Upload flow.** `BEGIN` → `CHUNK`s in order (each waits for its ACK; on `NAK BAD_SEQUENCE` resend from the ACK'd offset) → `END`. "Run now" in the app = upload to **slot 0xFE** (scratch), then `RUN 0xFE`. Slots 0–7 are the saved "tricks", launchable from the robot without the phone. (v1 used slot 0 for "run now" and 1–7 for saved tricks; a v1.1 robot with scoped programs treats slot 0 as an ordinary saved slot.)

## Messages (robot → app)

| Type | Name | Payload |
|---|---|---|
| 0x80 | ACK | cmd u8, value u16 |
| 0x8F | NAK | cmd u8, error u8 |
| 0x81 | INFO | fw_major, fw_minor, bytecode_ver, max_prog u16, num_slots, max_scripts, max_vars, **syscall bitmap [32]** (offset 8), event bitmap u16 for events 0–15 (40), led_count (42), touch_pads (43), name[16] (44), event bitmap u16 for events 16–31 (60), **feature flags u8 (62)**, reserved u8 (63) — 64 bytes |
| 0x82 | PONG | echo |
| 0x85 | SLOTS | count u8, then per slot 20 bytes: slot, flags (bit0 used, bit1 autorun), size u16, name[16]; then, when programs are scoped, **scope u16** |
| 0x90 | TELEMETRY_DATA | see below (44 bytes) |
| 0x91 | TRACE_DATA | running u8, n u8, n × {state u8 (0 idle, 1 run, 2 wait), pc u16}, nv u8, nv × float32 |
| 0x92 | STATUS | running u8, slot u8 (0xFF idle), last_error u8 — sent on every start/stop |
| 0x93 | ERROR | runtime error u8, script u8, pc u16 |
| 0x94 | SCOPE | scope u16, state u8 (0 no child, 1 ready, 2 switching) — sent when the link is granted and on every active-child change |

**TELEMETRY_DATA:** `t_ms u32 | line[8] | edge[4] | depth[4] | distance u16 (cm×10) | pitch i16 (°×10) | roll i16 | yaw i16 | touch bits u8 | sound u8 | joyX i8 | joyY i8 | buttons u16 | flags u8 (b0 remote, b1 imu ok, b2 shaken, b3 cliff guard) | motorL i8 | motorR i8 | line_pos i8 | mood u8 | reserved u8 | heading u16 (°×10) | magnet strength u8 | mag ok u8`

`touch bits` bit 0 = the TTP223. `buttons` bit 0 = A, bit 1 = B, bit 2 = joystick push.

## NAK error codes

1–15 = load errors from `opcodes.json` (`BAD_CRC`, `BAD_SYSCALL`, …). Link errors: `0x41 BAD_SLOT`, `0x42 BAD_SEQUENCE`, `0x43 TOO_LARGE`, `0x44 CRC_MISMATCH`, `0x45 STORAGE`, `0x46 EMPTY_SLOT`, `0x47 UNKNOWN_CMD`, `0x48 BAD_ARGS`, and from v1.1:

| Code | Name | When |
|---|---|---|
| `0x49` | SCOPE_CHANGED | The active child changed since the client's `scope` (or during a save). Nothing was saved or run. |
| `0x4A` | NO_PROFILE | No child is active (SCOPE state 0) |
| `0x4B` | BUSY | A storage request is already running. Retry after 200 ms, for up to 5 s. |
| `0x4C` | NOT_AUTHORIZED | The link has no grant (see *Access*). v1 firmware answers `BAD_SEQUENCE` here; clients treat both alike. |
| `0x4D` | LOCKED | Reserved for a future Licence gate. Never sent yet. |

A storage failure, or a store that needs recovery, is reported as `0x45 STORAGE`.

## Access (v1.1, Home firmware with child profiles)

A link is **granted** when the Bluetooth link is up and the product handshake (`device.hello`) has completed on that same connection. A grant belongs to the link, not to a child, and ends when the link drops.

Without a grant only `HELLO` and `PING` are answered; everything else gets `NAK NOT_AUTHORIZED`, and status, error, telemetry and trace messages are not sent. **`STOP` is honoured on any link.**

**Feature flags (INFO byte 62).** v1 firmware leaves it 0.

| Bit | Meaning |
|---|---|
| 0 | Programs are stored per child ("scoped") |
| 1 | This link is granted |
| 2 | Reserved for a Licence gate (always 0 for now) |

A client sends `TELEMETRY` and `TRACE` only when bit 1 is set or bit 0 is clear.

The robot cannot tell which parent account owns the child. The app must stop forwarding Blocks writes whenever the active child is not one of the signed-in parent's.

## Active child (v1.1)

With scoped programs the robot keeps a 16-bit `scope`. It is never 0, grows by one on every change of the active child (including to "no child" and while switching) and wraps past 0. Every `SCOPE` message carries the current value.

When the active child changes, the robot, in this order: stops any program started from the app link, drops any unfinished upload and the scratch program, sends `STATUS`, then sends `SCOPE`.

On `SCOPE` the app drops its cached slot list, abandons any upload in progress, calls `LIST` again and shows the new child's programs (or "select a child" for state 0). Every command that has an optional `scope` field carries the latest value the app has seen; on a mismatch the robot answers `NAK SCOPE_CHANGED` and does nothing. If the scope changes while a save is running, nothing is saved. With no active child, slot commands get `NAK NO_PROFILE`.

## Slots (v1.1)

Slots **0–7** belong to the active child; `num_slots` stays 8. Slot **`0xFE` is scratch**: RAM only, never saved, validated like any program, one program at a time. It is replaced by the next upload to `0xFE` and cleared on a link drop and on any scope change.

Storage works in the background and handles one request at a time (`NAK BUSY` otherwise). Reply timeouts: `LIST`, `DELETE`, `RUN` up to 3 s; `UPLOAD_END` up to 6 s. `RUN` of a saved slot loads it from the child's store and ACKs once it has started (`NAK EMPTY_SLOT` if the slot is empty). `SET_AUTORUN` is not supported while programs are scoped.

Compatibility: a v1 editor on v1.1 firmware has no `scope` field and uploads "run now" to slot 0, which would overwrite that child's first saved program, so ship the editor change together with the firmware. A v1.1 editor on v1 firmware sees byte 62 = 0 and falls back to v1 behaviour.

## Coexistence with the full Elxie firmware

When block coding is merged into the main firmware (Pet / RC / Challenge), keep this service and these commands unchanged and add the game commands (results sync, level push) as new types in a separate range (0x40–0x6F). The app then talks to one protocol.
