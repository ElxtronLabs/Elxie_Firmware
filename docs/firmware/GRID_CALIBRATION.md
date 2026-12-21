# Grid mat: one Forward = one square

Code: `firmware/robot/src/blocks/grid_step.*` (logic, PC-tested), `grid.*` (serial commands, saved calibration), Motion's `GRID` mode (`motion.cpp`). Settings: `blocks_config.h`, section "Grid mat". Tool: `tools/factory/CALIBRATE_GRID.bat`. Test: `bash firmware/robot/test_host/grid/run.sh`.

Status: grid steps run **only from the serial commands below**. Card Coding's Forward card still drives for 1 s; Adventure 2 will use grid steps later.

## Mat

| Measure | Value |
|---|---|
| White square | 275 mm |
| Black line | 20 mm |
| One square, centre to centre (one Forward) | 295 mm |
| Grid, outer edge to outer edge | 1200 mm |

Squares 1-16, row by row from the top left. Start: square 14 (bottom row, second from the left), facing up.

## How a step works (no wheel encoders)

1. Drive straight at `GRID_SPEED` (35 %), held straight by the gyro.
2. The next line counts when 3 or more of the 8 line sensors see black for 2 readings in a row (one noisy reading does not count). A line already under the sensor bar at the start counts too.
3. From the line's leading edge, drive on 205.5 mm + trim: the sensor bar is about 48 mm ahead of the wheel axle (`GRID_SENSOR_OFFSET_MM`, an estimate the trim corrects), so the axle ends on the next square's centre. Distance = calibrated speed x time.
4. Every step re-syncs on its own line, so errors don't add up from square to square.

A step stops early and reports why: no line within 355 mm, black longer than 60 mm (not a grid line), 6 s timeout, not calibrated, or lifted / tilted / `gridstop`. After a failed step the position is unknown: put ELXIE on a square centre and send `gridreset` or `gridplace`. A step that would leave the mat is refused without moving ("off the mat" face).

Limitation: speed drops as the battery runs down. In the PC simulation, a robot 7 % slower than at calibration stops up to about 15 mm short, but the error does not grow over 3 squares. Recalibrate the speed if stops drift; a battery correction or encoders can come later.

## Calibration (`CALIBRATE_GRID.bat`)

Robot on USB, Home firmware, serial monitor closed, mat flat in even light.

1. **Line sensors (no motors):** ELXIE on a white square; slide it slowly by hand across a black line and back, 3 times. Saves white/black for the 8 line sensors in `/ircal.bin` (the same IR calibration the app uses). Fails if a sensor saw no line.
2. **Speed run:** ELXIE centred on square 14 facing up. It drives 14 → 10 → 6 → 2 and times the 2 gaps between the 3 lines' leading edges (exactly 295 mm each). Saves mm/s in `/gridcal.bin`. Fails if the gaps differ by more than 10 % or the speed is outside 40-800 mm/s.
3. **Stop trim:** ELXIE back on 14 facing up; 3 single steps. After each, measure from the centre of the wheels to the near edge of the black line ahead (centred = 137.5 mm). The tool averages how far it stopped past (+) or short (-) of the centre and saves the trim (limit ±60 mm).

Redo it after changing the mat, wheels, motors or `GRID_SPEED` (a saved speed measured at another `GRID_SPEED` is ignored).

## USB serial commands (115200 baud)

| Command | What it does |
|---|---|
| `gridcal line start` / `gridcal line done` | Line sensor calibration by hand (no motors); prints each sensor's white/black. `GRIDCAL LINE OK` / `FAILED sensors ...` |
| `gridcal speed` | Speed run from square 14 facing up. `GRIDCAL SPEED OK 152.3 mm/s at 35% (gaps differ 1.2%), now on square 2` |
| `gridtrim <mm>` | ELXIE stopped `<mm>` past the centre (negative = short): trim is corrected and saved. `gridtrim reset` sets it to 0 |
| `gridstep` | One square forward. `GRID STEP OK square 10 heading up line 21 mm` |
| `gridturn left` / `right` | Quarter turn on the spot (gyro). `GRID TURN OK heading left` |
| `gridplace <1-16> <up/right/down/left>` | Tell ELXIE where it is |
| `gridreset` | Same as `gridplace 14 up` |
| `grid?` | Square, heading, speed, trim |
| `gridstop` | Stop a running step |

The commands put the robot in Blocks mode (like `calmag`). Motors run only on `gridcal speed`, `gridstep` and `gridturn`.

## Test checklist (on the robot, supervised)

1. `grid?` after flashing: "speed not calibrated". `gridstep`: refused, no movement.
2. `CALIBRATE_GRID.bat`: `GRID_RESULT=OK`.
3. `gridreset`, then `gridstep` x3: ends centred on square 2 (within about 1 cm); a 4th `gridstep`: "off the mat", no movement.
4. `gridturn left`, `gridstep`: square 1. `grid?` shows square 1 heading left.
5. Lift ELXIE during a step: it stops, `GRID STEP FAILED stopped ...`.
6. Mission paths from the Game Guide (start 14 up): Forward x3 = square 2 (cake); Forward, Forward, Left, Forward = square 5 (star); Right, Forward, Left, Forward, Forward = square 7 (2.6 target, avoiding 10).
7. Repeat 3 with a low battery; note the stop error.
