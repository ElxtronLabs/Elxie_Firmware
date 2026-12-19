# ELXIE product contract

Canonical, versioned contract between the app and the robot (firmware repository). The UI pins a released version.

| File | Purpose |
|---|---|
| `VERSION` | Contract version. `0.2.0` (0.1.0 accepted by the UI developer; the 0.2.0 telemetry fields await review) |
| `product/FREE_RIDE.md` | Semantics: ownership, drive, telemetry, safety, error handling |
| `product/messages.json` | Machine-readable message registry (names, types, fields, ranges, errors) |
| `fixtures/valid.json`, `fixtures/invalid.json` | Frames both sides must accept / reject |
| `tools/check-fixtures.mjs` | `node contracts/tools/check-fixtures.mjs` checks the fixtures against the registry (no dependencies). `--emitted frames.json` checks frames the robot produced; the protocol host test uses it |

[Cardless sync fixture 0.1.0](product/SYNC_FIXTURE.md) is an isolated development extension. Its [example frames](product/sync-fixture-0.1.0.frames.json) are separate from the production registry.

Scope today: Free Ride. Other operations are added with their features (PROTOCOLS.md §6 lists the later ones).
