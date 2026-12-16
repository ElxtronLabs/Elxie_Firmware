# Straight driving and runaway-spin fixes (Dec 2026)

Problems: the robot pulled right when driving forward (straight backward), and sometimes kept
turning on its own, in Free Ride, app driving, games and Blocks (app connected).

## What changed

| # | Fix | Where |
| --- | --- | --- |
| 1 | `rcdebug` USB command: live joystick ask vs wheel output, heading-hold state and gyro rate | `MotorController` |
| 2 | Gyro straight-line hold for Free Ride, app driving and all games: when both wheels are asked for the same speed, the gyro keeps the heading. Capped correction, switches off past 30 degrees of drift | `MotorController`, `BoardConfig.h` (`DRIVE_HOLD_*`) |
| 3 | Per-wheel trim, forward and backward separately, also used by Elxie Blocks | `BoardConfig.h` (`MOTOR_TRIM_*`), `src/blocks/motors.cpp` |
| 4 | Smoother remote joystick: the dead zone is rescaled (turns start from 0), and turning is gentler at speed (`RC_TURN_AT_SPEED`); wheel speeds are scaled together instead of clipped | `EspNowProtocol.cpp`, `RobotController.cpp` |
| 5 | Remote: every multiplexer channel is read twice (the first reading still carried the previous channel: forward leaked into X = pull to the right), and the real stick centre is measured at power-on | `remote/firmware/src/REMOTE_espnow.ino` |
| 6 | Input watchdog: a held joystick that goes quiet counts as released. Remote: 0.3 s. App: 0.6 s, only for messages with `"ka":1`; the app's drive joystick now repeats a held direction every 150 ms with that flag | `RobotController.cpp`, `BleProtocol.cpp`; elxie-ui `ControlPanel.tsx` |

Also: `yawtest` checks `IMU_YAW_SIGN`, which both the new hold and the Blocks heading hold use.
If that sign is wrong, Blocks "move" blocks curl round and "turn" blocks keep turning.

## USB checks (115200 baud, robot on the home screen)

| Command | What to do | Good result |
| --- | --- | --- |
| `yawtest` | Keep still, then turn Elxie LEFT by hand a quarter turn within 6 s | `YAWTEST RESULT OK`. If it says WRONG, change `IMU_YAW_SIGN` as printed and reflash |
| `drivetest` | Floor, 1 m free. Drives 1.5 s forward and back WITHOUT the hold | Shows which way it pulls and which `MOTOR_TRIM_*` to lower (only needed for a big pull) |
| `rcdebug` | Type, then drive with the remote; type again to stop | Straight stick: `hold on`, yaw stays near 0 |

## Test order

1. Flash robot and remote.
2. `yawtest` must say OK (fix the sign first if not).
3. Free Ride, stick straight forward 3 m: should go straight. Same backward.
4. Free Ride, push forward slightly off-centre: gentle curve, no sudden swing.
5. App Free Ride: hold a direction, then switch the phone off / leave the app: robot stops within ~0.6 s.
6. Remote: hold forward, switch the remote off: robot stops within ~0.3 s.
7. Driving Pro and Inverted Drive: straight sections stay straight.
8. Blocks: "move forward 2 s" goes straight; "turn right 90" stops at about 90.
