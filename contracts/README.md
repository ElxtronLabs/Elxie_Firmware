# ELXIE product contract

Canonical, versioned contract between the app and the robot (firmware repository). The UI pins a released version.

| File                                           | Purpose                                                                                                                                                                                        |
| ---------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `VERSION`                                      | Contract specification version. `0.3.0` is the P3 review target.                                                                                                                               |
| `product/COMPANION.md`                         | P3 enrollment, device and active profile state, both-child progression sync, automatic status and the Free Ride connection sequence                                                            |
| `product/FREE_RIDE.md`                         | Existing P2 ownership, drive, feedback, safety and telemetry fields                                                                                                                            |
| `product/messages.json`                        | Machine-readable message registry (names, types, fields, ranges, errors)                                                                                                                       |
| `fixtures/valid.json`, `fixtures/invalid.json` | Frames both sides must accept / reject                                                                                                                                                         |
| `tools/check-fixtures.mjs`                     | `node contracts/tools/check-fixtures.mjs` checks the fixtures against the registry (no dependencies). `--emitted frames.json` checks frames the robot produced; the protocol host test uses it |

[Cardless sync fixture 0.1.0](product/SYNC_FIXTURE.md) is an isolated development extension. Its [example frames](product/sync-fixture-0.1.0.frames.json) are separate from the production registry.

The product registry and fixtures are canonical here. Clients pin a reviewed version. The P3 fixtures are marked `since: "0.3.0"`; the registry checker validates them while the P2 runtime suite exercises the existing implementation. Passing schema fixtures alone does not establish P3 firmware support. The binary Blocks service has its own contract.
