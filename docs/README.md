# Elxie documentation

| Folder | Document | What it covers |
|---|---|---|
| `../contracts/` | [Product contract](../contracts/README.md) | **Current** app-robot contract (Free Ride) with fixtures; replaces the legacy JSON contract below as P2 lands |
| `hardware/` | [PINOUT.md](hardware/PINOUT.md) | Every robot and remote pin, I2C addresses, IR multiplexer channels, power, free pins, wiring cautions |
| `firmware/` | [Profile system implementation report](firmware/PROFILE_SYSTEM_REPORT.md) | What A1–A8 built, how the robot behaves and what remains open |
| `firmware/` | [Profile system test report](firmware/PROFILE_SYSTEM_TEST_REPORT.md) | Verified checks, board test procedures and app integration gates |
| `firmware/` | [Profile storage development log](firmware/dev_lop.md) | A1–A8 implementation changes and verification |
| `firmware/` | [Profile storage development baseline](firmware/PROFILE_STORAGE_BASELINE.md) | Start here for A1–A4, port behavior and outstanding decisions |
| `firmware/` | [Card-game calibration plan](firmware/CARD_GAME_CALIBRATION_PLAN.md) | Exact 30 cm movement/turn procedure, trial tables, acceptance gates and mission implementation handoff |
| `firmware/` | [Code cards and calibration](firmware/CODE_CARDS.md) | Supplied card designs, reader encoding, printing/calibration, profile-card constraints and Adventure 2 gaps |
| `firmware/` | [Mission engine proposal](firmware/MISSION_ENGINE.md) | Game developer's mission interfaces and Adventure 1 scoring rules |
| `core-docs/` | [Planning references](core-docs/README.md) | Six supplied planning and verification snapshots |
| `firmware/` | [Game modes and two profiles](firmware/GAME_MODES_AND_PROFILES.md) | Parallel development, internal flash, card linking and integration tests |
| `firmware/` | [Two-developer implementation guide](firmware/PARALLEL_DEVELOPMENT.md) | Separate profile and game tasks, shared tests and integration checkpoints |
| `firmware/` | [TESTBENCH_README.md](firmware/TESTBENCH_README.md) | Hardware testbenches, factory station, pairing, compass and tilt calibration |
| `app/` | [Communication_JSON_Contract.md](app/Communication_JSON_Contract.md) | Legacy Bluetooth JSON messages; being replaced by `contracts/` (see its header for what is already removed) |
| | [APP_BATTERY_DISPLAY.md](app/APP_BATTERY_DISPLAY.md) | How the app shows robot and remote battery |
| | [APP_TRUST_PETTING.md](app/APP_TRUST_PETTING.md) | Trust level and petting in the app |
| `blocks/` | [BLOCKS_README.md](blocks/BLOCKS_README.md) | Elxie Blocks inside the Home firmware: Blocks mode, My Programs, pairing |
| | [../blocks/spec/](../blocks/spec/) | Block catalog, bytecode format, Bluetooth protocol (in the `blocks/` folder) |
| `product/` | [Dimensioned 30 cm grid](product/Elxie_Mat_30cm_Grid.jpeg) | Confirmed 4×4 numbering, 30 cm tape-centre pitch, 120 cm grid span; start at 14 facing 10 |
| `product/` | [Elxie_Code_Cards.pdf](product/Elxie_Code_Cards.pdf) | Selected revised three-sheet pack: codes 1–15, including Owl/Turtle and Oops/Clear; combined white/black calibration card; printed STOP excluded |
| `product/` | [Elxie_MVP_Home_Edition.pdf](product/Elxie_MVP_Home_Edition.pdf) | MVP product document |

The design document, technical documentation, circuit pinout and Blocks guide also exist as online docs and PDFs shared in the team.
