# Elxie documentation

| Folder | Document | What it covers |
|---|---|---|
| `architecture/` | [New Architecture and System Design](architecture/New%20Architecture%20and%20System%20Design.md) | Overall system design and the move to the current architecture |
| `hardware/` | [PINOUT.md](hardware/PINOUT.md) | Every robot and remote pin, I2C addresses, IR multiplexer channels, power, free pins, wiring cautions |
| `firmware/` | [TESTBENCH_README.md](firmware/TESTBENCH_README.md) | Hardware testbenches, factory station, pairing, compass and tilt calibration |
| | [Elxie_MAINBOT.md](firmware/Elxie_MAINBOT.md) | Older Arduino IDE board settings (the PlatformIO settings in `firmware/robot/platformio.ini` are the current ones) |
| `app/` | [Communication_JSON_Contract.md](app/Communication_JSON_Contract.md) | **The contract** between app and robot: every Bluetooth JSON message |
| | [APP_BATTERY_DISPLAY.md](app/APP_BATTERY_DISPLAY.md) | How the app shows robot and remote battery |
| | [APP_TRUST_PETTING.md](app/APP_TRUST_PETTING.md) | Trust level and petting in the app |
| `blocks/` | [BLOCKS_README.md](blocks/BLOCKS_README.md) | Elxie Blocks inside the Home firmware: Blocks mode, My Programs, pairing |
| | [../blocks/spec/](../blocks/spec/) | Block catalog, bytecode format, Bluetooth protocol (in the `blocks/` folder) |
| `games/` | `*_plan.md`, `echo_memory.md` | Design plans for the games |
| `product/` | [Elxie_MVP_Home_Edition.pdf](product/Elxie_MVP_Home_Edition.pdf) | MVP product document |

The design document, technical documentation, circuit pinout and Blocks guide also exist as online docs and PDFs shared in the team.
