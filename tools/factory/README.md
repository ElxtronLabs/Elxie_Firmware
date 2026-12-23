# Factory and test tools

One-click tools for building, flashing, pairing, calibrating and testing Elxie robots and hand remotes. Windows only: double-click the `.bat` files in this folder. The PowerShell scripts that do the work are in `scripts/`. Logs are written to `logs\` at the root of the repository.

| File | Does |
|---|---|
| `FACTORY_SETUP.bat` | **Factory station**: one robot + remote set, step by step (remote firmware, robot firmware, pairing, compass), recorded in `logs\factory_record.csv` |
| `BUILD_HOME_FIRMWARE.bat` | Builds the robot firmware (`firmware/robot`) |
| `FLASH_HOME_FIRMWARE.bat` | Builds and flashes the robot firmware, shows the boot log |
| `FLASH_HOME_FIRMWARE_UNLOCKED.bat` | **Development only.** Same, but every mission is open (build `esp32s3_unlocked`, no stars written), to test a later adventure. Flash `FLASH_HOME_FIRMWARE.bat` again for the normal locks |
| `CHECK_ROBOT.bat` | Reads the robot's flash chip and a 25 s boot log into `logs\` |
| `CALIBRATE_COMPASS.bat` | Compass calibration, once per robot (it spins for 6 s) |
| `CALIBRATE_CARDS.bat` | Card slot calibration, once per robot (empty slot, white card, black card), then a card check |
| `CALIBRATE_GRID.bat` | Grid mat calibration, once per robot, on the printed mat: line sensors (by hand), 3-square speed run, stop trim from 3 measured steps |
| `CHECK_ALL_CARDS.bat` | Reads every code card one by one (plus calibration card and empty slot), records the 6 slot sensors and saves a report `logs\card_check_<date>_<time>.txt` to send to the developers. Read-only |
| `IR_TEST.bat` | IR sensor test page (Edge/Chrome): live view of all 16 IR sensors in their real places, order finder, stuck/dead check, card decode. Uses the Home firmware |
| `TILT_TEST.bat` | Checks the tilt (pitch/roll) settings on a robot |
| `TESTBENCH.bat` / `TESTBENCH_UI.bat` | Robot hardware testbench (`firmware/testbench/robot`), with or without the dashboard |
| `OPEN_TESTBENCH_UI.bat` | Opens the robot testbench dashboard (`tools/dashboards/testbench-ui`) |
| `FLASH_REMOTE_FIRMWARE.bat` | Flashes the hand remote (`firmware/remote`) |
| `REMOTE_TESTBENCH.bat` | Remote hardware testbench (`firmware/testbench/remote`) and dashboard |
| `OPEN_REMOTE_TESTBENCH_UI.bat` | Opens the remote testbench dashboard |
| `PAIR_ROBOT_AND_REMOTE.bat` | Factory pairing of one robot with one remote |

The first run installs PlatformIO into `%USERPROFILE%\.platformio\penv`. The robot testbench also needs ESP-IDF 5.x.

Step-by-step factory and testbench instructions: [`docs/firmware/TESTBENCH_README.md`](../../docs/firmware/TESTBENCH_README.md).

## USB checks (115200 baud, robot on the home screen)

| Command | What it does |
|---|---|
| `pair` / `unpair` | Pair with the remote that is switched on with A + B held / forget the remote |
| `battery?` | Robot and remote battery |
| `calmag`, `compass?` | Compass calibration and reading |
| `tilttest`, `tilt` | Tilt-axis check and live tilt |
| `yawtest`, `drivetest`, `rcdebug` | Straight-driving checks (on branch `fix/drive-straight-and-failsafes`, see `docs/firmware/DRIVE_FIXES.md`) |
