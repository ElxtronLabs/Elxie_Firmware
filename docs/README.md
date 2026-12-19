# Elxie documentation

| Folder | Document | What it covers |
|---|---|---|
| `../contracts/` | [Product contract](../contracts/README.md) | **Current** app-robot contract (Free Ride) with fixtures; replaces the legacy JSON contract below as P2 lands |
| `hardware/` | [PINOUT.md](hardware/PINOUT.md) | Every robot and remote pin, I2C addresses, IR multiplexer channels, power, free pins, wiring cautions |
| `firmware/` | [Game modes and two profiles](firmware/GAME_MODES_AND_PROFILES.md) | Parallel development, internal flash, card linking and integration tests |
| `firmware/` | [Two-developer implementation guide](firmware/PARALLEL_DEVELOPMENT.md) | Separate profile and game tasks, shared tests and integration checkpoints |
| `firmware/` | [TESTBENCH_README.md](firmware/TESTBENCH_README.md) | Hardware testbenches, factory station, pairing, compass and tilt calibration |
| `app/` | [Communication_JSON_Contract.md](app/Communication_JSON_Contract.md) | Legacy Bluetooth JSON messages; being replaced by `contracts/` (see its header for what is already removed) |
| | [APP_BATTERY_DISPLAY.md](app/APP_BATTERY_DISPLAY.md) | How the app shows robot and remote battery |
| | [APP_TRUST_PETTING.md](app/APP_TRUST_PETTING.md) | Trust level and petting in the app |
| `blocks/` | [BLOCKS_README.md](blocks/BLOCKS_README.md) | Elxie Blocks inside the Home firmware: Blocks mode, My Programs, pairing |
| | [../blocks/spec/](../blocks/spec/) | Block catalog, bytecode format, Bluetooth protocol (in the `blocks/` folder) |
| `product/` | [Elxie_MVP_Home_Edition.pdf](product/Elxie_MVP_Home_Edition.pdf) | MVP product document |

The design document, technical documentation, circuit pinout and Blocks guide also exist as online docs and PDFs shared in the team.
