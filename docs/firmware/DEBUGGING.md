# Debugging the robot and the remote

Open a serial monitor at **115200 baud, Newline** (Arduino IDE → Tools → Serial Monitor), on the robot's or the remote's COM port.

## 1. Check that both run the same firmware

Each board prints one line when it starts:

```
ROBOT fw 2026.12.15 (v3.0.0, built Dec 15 2026 ...) leftMotorInvert=0 rightMotorInvert=0 freeRideSpeed=70%
REMOTE fw 2026.12.15 (built Dec 15 2026 ...) stick=normal requirePairing=1
```

Once the paired remote is on, the robot also prints what the remote reported:

```
[Remote] fw 2026.12.15 stick=normal centre X 516 Y 508
[Remote] WARNING remote fw ..., robot fw ...: flash both from the same download
```

The warning means the robot and the remote were flashed from different downloads. Flash both again from the same folder (`FLASH_HOME_FIRMWARE.bat`, `FLASH_REMOTE_FIRMWARE.bat`). `remote?` on the robot prints the same any time. A remote that reports nothing has firmware older than 2026.12.15.

Bump `ROBOT_FW_DATE` (robot, `config/BoardConfig.h`) and `REMOTE_FW_VERSION` (remote, `remote_config.h`) together whenever either firmware changes.

## 2. Find a direction problem in two steps

| Step | Board | Command | Good result |
|---|---|---|---|
| 1 | Remote | `stick?` | Pushing the stick forward, back, left, right prints FORWARD, BACK, LEFT, RIGHT |
| 2 | Robot (wheels off the table) | `dirtest` | Each wheel rolls forward: top of the wheel towards the front |

- Step 1 wrong: change `STICK_ROTATED` in `firmware/remote/src/remote_config.h`, flash the remote.
- Step 2 wrong for one wheel: `dirtest` prints which setting to change (`MOTOR_B_INVERT` = left wheel, `MOTOR_A_INVERT` = right wheel, in `firmware/robot/src/config/BoardConfig.h`), flash the robot.
- Both right but driving is still wrong: `rcdebug` on the robot prints what the robot receives and what each wheel gets.

Never fix a stick problem in the robot, or a wheel problem in the remote: the menu and the other modes then go wrong.

## 3. All USB commands

**Robot** (on the home screen; motor tests refuse to run in Blocks or a game)

| Command | What it does |
|---|---|
| `remote?` | Paired remote, its firmware and stick settings |
| `battery?` | Robot and remote battery |
| `dirtest`, `dirtest left`, `dirtest right` | Spins each wheel forward for 1 s and says which setting to change if it rolls backward |
| `rcdebug` | Wheel values 5 times a second while driving (again to stop) |
| `yawtest` | Checks the gyro direction (turn the robot left by hand) |
| `drivetest` | Drives forward and back, reports the drift |
| `cardtest`, `calcards`, `cards?` | Card reader (see CODE_CARDS.md) |
| `irstream on` / `off`, `irinfo?` | All 16 IR sensors, for the IR test page (`IR_TEST.bat`) |
| `calmag`, `compass?`, `tilttest`, `tilt` | Compass and tilt checks |
| `pair`, `unpair`, `cancel` | Remote pairing |

**Remote**

| Command | What it does |
|---|---|
| `info?` | Firmware version, settings, paired robot, stick centre |
| `stick?` | 10 s of raw stick values, what is sent, and the direction the robot will see |
| `battery?` | Remote battery |

## 4. Where the code is

| Part | Folder or file |
|---|---|
| Robot settings | `firmware/robot/src/config/BoardConfig.h` |
| Robot drive path | remote packet `communication/EspNowProtocol.cpp` → Free Ride mix `core/RobotController.cpp` → wheels `hardware/MotorController.cpp` |
| Remote settings | `firmware/remote/src/remote_config.h` |
| Remote modules | `inputs` (stick, buttons), `radio` (ESP-NOW, pairing), `battery`, `haptic`, `debug`; `REMOTE_espnow.ino` only ties them together |
| Old merged firmware (not built) | `firmware/robot/legacy/` |
