// ============================================================================
//  Elxie Blocks inside the Home firmware — block-engine configuration
//  Copied from firmware/main/board_config.h (the Block Code firmware), so the
//  blocks behave the same on both firmwares. Pins match src/config/BoardConfig.h.
//  Values still marked (CHECK) are tuning guesses to verify on the robot.
// ============================================================================
#pragma once

#define ELX_FW_NAME        "Elxie Home"
#define ELX_FW_MAJOR       0
#define ELX_FW_MINOR       1
#define ELX_BLE_NAME       "ELXIE"          // advertised name (suffix: last 2 MAC bytes)

// ---------------------------------------------------------------- I2C
#define PIN_I2C_SDA        8
#define PIN_I2C_SCL        9
#define I2C_FREQ_HZ        400000

// ---------------------------------------------------------------- OLED face
// SSD1306 128x64 over I2C. For SH1106 change the U8G2 constructor in face.cpp.
#define OLED_I2C_ADDR      0x3C
#define OLED_WIDTH         128
#define OLED_HEIGHT        64

// ---------------------------------------------------------------- IMU
// MPU6050
#define IMU_I2C_ADDR       0x68
#define IMU_I2C_ADDR_ALT   0x69    // tried if nothing answers at 0x68 (AD0 pulled high)
#define IMU_YAW_SIGN       (+1)    // +1 if turning LEFT gives positive gyro Z
#define IMU_PITCH_SIGN     (+1)    // +1 if nose-down reads as positive pitch (TILT_TEST.bat, Oct 2026: +1)
#define IMU_ROLL_SIGN      (-1)    // +1 if right-side-down reads as positive roll (TILT_TEST.bat, Oct 2026: -1)
#define IMU_SWAP_PITCH_ROLL 1      // 1 if the MPU6050 is mounted turned 90 degrees (pitch and roll swapped)
                                   // Run TILT_TEST.bat (serial "tilttest") to get these three values.
#define TILT_EVENT_DEG     25      // "when tilted" threshold
#define SHAKE_G            0.7f    // |accel - 1g| above this counts as shaking
#define SHAKE_HOLD_MS      600     // "shaken?" stays true this long

// ---------------------------------------------------------------- Drive motors
// TB6612FNG, wired as in the game code (RobotController drives B = left, A = right,
// IN1 high = forward on both, no inversion). PWM via analogWrite (8 bit, 1 kHz) like the games.
#define PIN_MOTOR_STBY     14
#define PIN_MOTOR_L_PWM    21      // PWMB
#define PIN_MOTOR_L_IN1    47      // BIN1
#define PIN_MOTOR_L_IN2    48      // BIN2
#define PIN_MOTOR_R_PWM    18      // PWMA
#define PIN_MOTOR_R_IN1    19      // AIN1  (GPIO19/20 are the S3's native USB pins)
#define PIN_MOTOR_R_IN2    20      // AIN2
#define MOTOR_MIN_DUTY     0.28f   // fraction of full duty where wheels start turning
#define MOTOR_MAX_SPEED    100     // global cap in % (lower it for younger kids)
#define MOTOR_RAMP_PER_S   400.0f  // max change in %/s (smooth starts, protects gears)

#define GYRO_STILL_MS      400     // the gyro's zero: ELXIE must stand still this long ...
#define GYRO_STILL_DPS     1.5f    // ... with readings no further apart than this
#define GYRO_ZERO_MAX_DPS  20.0f   // more is turning, not the sensor's zero

// Gyro turning
#define TURN_KP            1.6f    // % speed per degree remaining
#define TURN_MIN_SPEED     28.0f   // %, enough to overcome friction
#define TURN_MAX_SPEED     70.0f
#define TURN_EARLY_STOP_DEG 3.0f   // stop this many degrees early to absorb coasting
#define HEADING_HOLD_KP    1.2f    // % per degree drift while driving straight

// ---------------------------------------------------------------- IR array
// 16 IR channels through a CD74HC4067 16:1 analog mux.
#define PIN_MUX_S0         4
#define PIN_MUX_S1         5
#define PIN_MUX_S2         6
#define PIN_MUX_S3         17
#define PIN_MUX_SIG        1       // ADC1_CH0
#define PIN_IR_EMITTER     -1      // emitters always on
#define MUX_SETTLE_US      6
// Mux channel of each sensor (from the board file). Order: FL, FR, BL, BR.
#define IR_LINE_CHANNELS   { 0, 1, 2, 3, 4, 5, 6, 7 }   // left -> right (CHECK order)
#define IR_EDGE_CHANNELS   { 10, 8, 12, 13 }             // "BOTTOM_CH": downward, table-edge
#define IR_DEPTH_CHANNELS  { 9, 15, 11, 14 }             // "CORNER_CH" C1..C4
#define IR_DARK_IS_HIGH    1       // 1: raw ADC rises when surface is dark / far
#define IR_RAW_WHITE       300     // default calibration (overridden by stored calibration)
#define IR_RAW_BLACK       3300
#define LINE_IS_DARK       1       // 1 = dark line on light floor, 0 = light line on dark floor
#define LINE_THRESHOLD     50      // normalized 0..100
#define EDGE_THRESHOLD     85      // edge sensor normalized value meaning "no floor" (CHECK)
#define DEPTH_THRESHOLD    70      // depth sensor normalized value meaning "drop ahead"

// ---------------------------------------------------------------- Code-card slot
// The 4 bottom "edge" sensors and the 2 rear corner sensors were moved into the card slot
// (sunlight made them trigger falsely). Only the 2 front corner sensors (ch 9, 15) still
// look outward. With CARD_SLOT_SENSORS 1 the Blocks engine ignores the moved channels:
// no table-edge detection, no "picked up", and "object near" only at the front corners.
#define CARD_SLOT_SENSORS  1
#define CARD_CHANNELS      { 14, 8, 10, 12, 13, 11 }    // cells b0, b1, b2, b3, b4, P (card top to bottom); reversed on a
                                                    // robot whose slot is mirrored (calcard orient, saved per robot)
#define CARD_DEFAULT_THRESHOLD 800   // raw ADC; below = white cell (until CALIBRATE_CARDS saves real ones).
                                     // White cells read ~150-200; black cells 1200-3700; empty slot 1650-2850
#define CARD_WHITE_FRACTION 0.25f    // calibration: line this far from white towards black / empty
#define CARD_MIN_CONTRAST  300     // calcards: white and black card must differ by at least this
#define CARD_DEBOUNCE_MS   150     // a card must read the same this long to count
#define CARD_BAD_READ_MS   700     // a card reading wrong this long = "try again" (once)
#define CARD_POLL_MS       20      // slot read rate (50 Hz)
#define CARD_SETTLE_US     40      // mux settle time before reading a slot sensor
#define CARD_MAX_STEPS     20      // Card Coding: longest program
#define CARD_DRIVE_SPEED   50      // %, Forward / Back cards
#define CARD_DRIVE_SECS    1       // seconds, Forward / Back cards
#define CARD_HINT_MS       2500    // "Insert START card first" stays this long

// ---------------------------------------------------------------- Grid mat (Adventure 2)
// Measured on the printed mat (Dec 2026): 4 x 4 white squares numbered 1-16 row by row from
// the top left, black lines between and around them, start on square 14 facing up.
// Grid step = cross the next line, stop centred in the next square (src/blocks/grid_step.h).
// No wheel encoders: distance = calibrated speed x time, re-synced on every line.
// Card Coding's Forward card still drives CARD_DRIVE_SECS; grid steps run only from the
// serial commands in src/blocks/grid.cpp (gridcal, gridstep, ...) until Adventure 2 uses them.
// Calibration (line sensors, speed, trim) is saved in /ircal.bin and /gridcal.bin.
#define GRID_SQUARE_MM     275     // white square side
#define GRID_LINE_MM       20      // black line width
#define GRID_PITCH_MM      (GRID_SQUARE_MM + GRID_LINE_MM)   // 295: one Forward, centre to centre
#define GRID_SIZE          4       // squares per side (outer edge to outer edge = 4*275 + 5*20 = 1200 mm)
#define GRID_START_SQUARE  14      // bottom row, second from the left
#define GRID_SENSOR_OFFSET_MM 48   // line sensor bar ahead of the wheel axle (estimate; gridtrim corrects)
#define GRID_SPEED_DEFAULT 20      // %, one speed for the whole step. 35 % was ~0.65 m/s and still speeding up
                                   // after 2 s (robot test 21 Dec 2026). gridcal speed <pct> picks another;
                                   // the chosen speed is saved with its calibration and used by gridstep.
#define GRID_SPEED_MIN     12
#define GRID_SPEED_MAX     50
#define GRID_LINE_MIN_SENSORS 3    // this many of the 8 line sensors on black = a grid line
#define GRID_LINE_MAX_MM   60      // black longer than this is not a 2 cm grid line
#define GRID_SEEK_MAX_MM   (GRID_PITCH_MM + 60)  // no line within this: stop ("no line")
#define GRID_TIMEOUT_MS    6000    // one step never takes longer
#define GRID_TRIM_MAX_MM   60      // gridtrim limit, either way
#define GRID_TURN_DEG      90.0f   // gridturn: quarter turn (gyro)

// ------------------------------------------------------------ Adventure 3 (Bat Ears, src/blocks/bat_ears)
// ELXIE drives by itself here. "Seen" / "gone" distances are the mission engine's
// (games/missions/adventure3/Adventure3Config.h: 20 cm / 30 cm). Starting values, not robot-tested.
#define BAT_ROLL_PCT       18      // % slow roll (3.1, 3.3, 3.4) and the Freeze! shuffle (3.2)
#define BAT_SAFETY_CM      8       // always stop this close, whatever the rule says
#define BAT_ROLL_MAX_MS    8000    // rolled this long without seeing anything: stop and wait
#define BAT_RESUME_MS      600     // after the thing has gone, wait this long before rolling on
#define BAT_SHUFFLE_MS     1200    // Freeze!: each forward / back leg of the green light
#define BAT_BACK_MS        1000    // the BACK command: roll backward this long
#define BAT_SHOW_MS        1200    // 3.4: ELXIE stands still this long to show STOP, HAPPY, BEEP or FACE
#define BAT_RESULT_MS      2000    // 3.4: "Solved!" / "Try again" stays this long
#define BAT_APP_WAIT_MS    10000   // 3.3-3.5: wait this long for the app to join, then the remote plays
#define BAT_NO_APP_MS      2000    // "App not connected" stays this long
#define BAT_TAKE_MS        1000    // the app plays: remote A held this long takes the mission over
#define BAT_ASK_MS         8000    // "a different thing?": no pat in this time = no

// ------------------------------------------------------------ Adventure 4 (Road Runner, src/blocks/road_runner)
// ELXIE follows a road by itself (Motion FOLLOW, FOLLOW_KP). Starting values, not robot-tested.
#define ROAD_TABLE_SPEED   12      // %, the speed of every mission but 4.5 / 4.6: fixed, on every robot and surface (30 Dec 2026)
#define ROAD_SPEED_SLOW    ROAD_TABLE_SPEED  // % speed card Slow (4.5 / 4.6): the same base speed
#define ROAD_SPEED_MEDIUM  20      // % Medium
#define ROAD_SPEED_FAST    55      // % Fast where it is too fast for the curve
#define ROAD_SPEED_FAST_OK 35      // % Fast on an easy curve, where ELXIE must stay on the road
// 4.5 / 4.6: ELXIE first drives one learning lap at Slow and measures the circle. Tight: only Slow stays on it.
// Medium: Slow and Medium. Easy: all three. Smallest circle: 10 cm radius (below it the roll-in is nearly a lap).
// Not robot-tested.
#define ROAD_CURVE_TIGHT_MM 200.0f // radius below this = tight
#define ROAD_CURVE_EASY_MM  400.0f // radius from this on = easy (the 29 cm circle is medium)
#define ROAD_CURVE_SMALL_MM 150.0f // the child says it is a tight one: the small circle of the kit
#define ROAD_CURVE_GUESS_MM 290.0f // no gyro, so no learning lap: this circle
#define ROAD_LEARN_MAX_MS  60000   // not once round in this time: no circle
#define ROAD_TRACK_MM      95.0f   // between the wheels (estimate)
#define ROAD_LEAVE_MS      2200    // a speed too fast for the curve: roll in at Slow this long (a run counts from ROAD_MIN_MS) ...
#define ROAD_LEAVE_LOST_MS 100     // ... and off the road this long it has left: other tape or a dark floor is not the road again
#define ROAD_LEAVE_STEER   0.3f    // ... then speed up, with this share of the steering the curve needs: ELXIE drifts off
#define ROAD_LOST_MS       300     // no line seen this long while following = lost ("I'm lost")
#define ROAD_PAD_SENSORS   6       // this many of the 8 line sensors on black = the finish pad ...
#define ROAD_LINE_TICKS    2       // start line of a circle: more black than the road alone for this many control ticks ...
#define ROAD_LINE_SENSORS  6       // ... that went over this many of the 8 sensors, all at once or (at a slant) one after the other
#define ROAD_LINE_MS       700     // ROAD_PAD_SENSORS on black at once for longer than this: lifted, or a dark patch
#define ROAD_LINE_MAX_MS   4000    // the whole crossing at Slow, at a slant. Long: ELXIE may creep at a third of the speed expected
#define ROAD_LINE_GAP_MS   800     // at a slant the strip hides behind the road for this long in the middle of a crossing
#define ROAD_LINE_PAST_MS  50      // no strip for this long after it went over both ends of the bar: it is behind
#define ROAD_LINE_LONG_AGO 100000u // ms, no strip seen yet
#define ROAD_LINE_HOLD_MS  2500    // over the strip ELXIE steers as before it, for this long at most
#define ROAD_TURN_GAIN     5.0f    // circles: % per second of steady steering, learned while the tape is at the end of the bar: it comes to the middle
#define ROAD_TURN_MAX      14.0f   // % of it at most
#define ROAD_STALL_MS      400     // circles: steering hard (wheels ROAD_STALL_STEER % apart), but turned less than ROAD_STALL_DEG in this time = stuck:
#define ROAD_STALL_SLOW_MS 1000    // (steering gently: in this time)
#define ROAD_STALL_WAIT_MS 1500    // not this soon after the start: ELXIE still sets off, nearly straight
#define ROAD_STALL_DEG     2.0f
#define ROAD_STALL_STEER   8.0f
#define ROAD_STALL_STEP    6.0f    // a push as at the start, this much harder each time ...
#define ROAD_STALL_MAX     48.0f   // ... up to this
#define ROAD_STEER_AVG_S   0.5f    // ... with its average steering over about this long
#define ROAD_SENSOR_MM     10.0f   // between two line sensors (estimate): only for the slant of a start line
#define ROAD_PAD_GAP_MS    50      // a gap between the strips of the pad: shorter than this does not count
#define ROAD_PAD_MM        50.0f   // ... over this length (a tape across the road is no pad; 45 took some crossings for one). 4.3, 4.4, 4.7 only
#define ROAD_NO_ROAD_MS    1000    // the other missions have no pad: black this long = lifted or off the road, lost
#define ROAD_START_MS      1000    // after a start, ignore the pad this long (ELXIE may start on a start pad)
#define ROAD_SAFETY_CM     8       // something this close in front: stop (a safety stop, never resumes by itself)
#define ROAD_STRAIGHT_DPS  8       // curves: turning slower than this on average ...
#define ROAD_STRAIGHT_MS   300     // ... for this long is a straight; a turn of ROAD_CURVE_MIN_DEG up to a straight = a curve
#define ROAD_CURVE_BACK_DEG 20.0f  // turned back this far = the road bends the other way: that ends a curve too (less is steering)
#define ROAD_ASK_MS        8000    // "a different spot / fix?": no pat in this time = no
// The surface check before a run (src/blocks/road_surface.h): turn a little left and right, learn the table and the tape.
// Raw readings, 29 Dec 2026: tape about 700 to 1500 above a light wooden table, the wood itself varies by up to 300.
#define ROAD_SURFACE_DEG   30.0f   // this far to each side: the bar moves about 2.5 cm each way
#define ROAD_SURFACE_COAST_DEG 8.0f // wheels off this much early
#define ROAD_SURFACE_COAST_MAX 20.0f // measured in every turn, for the next one
#define ROAD_SURFACE_CENTRE_DEG 25.0f // ends with the tape under the middle sensors, at most this far from the start
#define ROAD_SURFACE_LEG_MS 1500   // one turn takes longer: the wheels cannot turn ELXIE
#define ROAD_SURFACE_MIN_RAW 400   // tape must be this much darker than the table (the printed lines of the mat: from 540)
#define ROAD_SURFACE_ROUGH 0.30f   // the table's own pattern, as a share of table to tape: more is too patterned
#define ROAD_SURFACE_MARGIN 0.10f  // white is set this much above the table's middle reading
// Steering on tracks taped by hand, with sharp bends: each wheel's speed corrected to keep the tape under
// the middle sensors. 4.2 looks for no corners. Readings on a wooden table (29 Dec 2026): wood up to 21, tape 75-93 under
// a sensor and 28-39 beside it.
#define ROAD_KICK_PCT      30      // % to get ELXIE rolling, at the start and after a corner: starting takes more than rolling, most of
#define ROAD_KICK_MS       150     // all on the grid mat. Always the same, this long (30 Dec 2026). 0 % = none
#define ROAD_PID_P         20.0f   // the steering: % with the tape at the end of the bar
#define ROAD_PID_I         0.0f    // % per second of that
#define ROAD_PID_D         3.0f    // % for the tape crossing half the bar in a second
#define ROAD_PID_I_MAX     8.0f    // % the I part gives at most
#define ROAD_PID_D_MS      60.0f
#define ROAD_CIRCLE_FLOOR  25      // the tape's faint edges count for its position from here (ROAD_LINE_FLOOR still says if it is there)
#define ROAD_CIRCLE_SIDE   40.0f   // tape last seen this far out (0..100) and gone: turn on the spot to that side ...
#define ROAD_SEARCH_DEG    100.0f  // ... and this far at most: farther round is the road ELXIE came on
#define ROAD_BREAK_SIDE    85.0f   // 4.4, the broken road: only a tape that went off the very end of the bar slipped away in a bend,
#define ROAD_BREAK_DEG     45.0f   // and only this far is it looked for. Anything else is the break: lost
#define ROAD_CIRCLE_SEARCH_MS 1000 // ... for this long at most, then lost
// Corners and junctions (src/blocks/road_follow.h has the rules; not in 4.2, 4.5, 4.6). Not robot-tested.
#define ROAD_CLEAR_BLACK   75      // branches on both sides, but only one reached this at its end: the other is a covered or worn line
                                   // (it read 52 to 63, a real one 100, 30 Dec 2026), so a corner and no T
#define ROAD_T_MAX_DEG     100.0f  // end of a T, the first way: no road by now, so try the other. Farther round ELXIE finds the road it came on
#define ROAD_T_LEFT        0       // end of a T: 0 = turn right, 1 = turn left
#define ROAD_BRANCH_SENSORS 4      // this many sensors on black, out to an end of the bar = a branch
#define ROAD_LINE_FLOOR    45      // a sensor darker than this (0..100) sees road. White floor and lines covered with white
                                   // tape read up to 23 on the robot (29 Dec 2026), black about 95; keep below LINE_THRESHOLD
#define ROAD_BRANCH_MIN_MM 7.0f    // shorter than this is a flicker, not a branch
#define ROAD_AFTER_TURN_MM 30.0f   // straightening up after a turn: no new branch this soon
#define ROAD_BRANCH_MAX_MM 60.0f   // black longer than this is not a road branch
#define ROAD_LOOK_MM       15.0f   // drive this far past a branch before deciding if the road goes on
#define ROAD_AXLE_MM       47.0f   // from the branch's near edge to where ELXIE turns: sensor bar to axle
                                   // (GRID_SENSOR_OFFSET_MM) + half a tape - coasting
#define ROAD_ROLL_MAX_MS   600     // never roll blind longer than this
#define ROAD_PAUSE_MS      150     // wheels at rest before and after the turn
#define ROAD_TURN_MIN_PCT  50.0f   // % turn on the spot: TURN_KP per degree to go to 90, between this and TURN_MAX_SPEED
                                   // (30 % did not move the robot, 29 Dec 2026)
#define ROAD_TURN_BLIND_PCT 50.0f  // no gyro: one power
#define ROAD_TURN_BOOST_PCT 90.0f  // most power, only while ELXIE does not get round
#define ROAD_TURN_CHECK_MS 100     // this often: turning slower than ROAD_TURN_SLOW_DPS = 10 % more power,
#define ROAD_TURN_SLOW_DPS 60      // faster than ROAD_TURN_FAST_DPS = 10 % less of that extra
#define ROAD_TURN_FAST_DPS 150
#define ROAD_TURN_STUCK_MS 1500    // turned less than ROAD_TURN_STUCK_DEG by now: stuck, stop (spares the motors)
#define ROAD_TURN_STUCK_DEG 8.0f
#define ROAD_TURN_MIN_DEG  25.0f   // from here a road under the middle sensors ends the turn: a bend can have any angle
#define ROAD_SQUARE_MIN_DEG 72.0f  // the same at a square corner. Sooner, the bar only cuts across the road at a slant and ELXIE
                                   // rejoins it at an angle (robot tests 29 and 30 Dec 2026)
#define ROAD_SQUARE_MM     4.0f    // square: the branch reaches two neighbouring sensors at its end within this distance
#define ROAD_CORNER_MAX_DEG 108.0f // no road by now: look back for it. Farther round is the road ELXIE came on (a U-turn)
#define ROAD_CORNER_MM     0       // turn this much later (+) or sooner (-) at a corner, to tune
#define ROAD_CORNER_PCT    12.0f   // % at most from the corner on: ELXIE stops in the right place
#define ROAD_COAST_S       0.06f   // it rolls on this long after the wheels stop: turn sooner when it comes fast ...
#define ROAD_COAST_MMPS    150.0f  // ... than this
#define ROAD_TURN_ANY_DEG  86.0f   // from here a road under any sensor does: ELXIE is parallel to it, a bit beside
#define ROAD_BACK_DEG      45.0f   // the road slipped away while stopping: turn back at most this far for it
#define ROAD_BACK_MAX_MS   900
#define ROAD_TURN_MAX_DEG  125.0f  // no road by now: the other way (T) or lost
#define ROAD_TURN_MAX_MS   4000    // the same limit in time
#define ROAD_TURN_BLIND_MS 200     // no gyro: this long instead of ROAD_TURN_MIN_DEG
// ELXIE measures its own speed on every tape it crosses squarely. Robot tests of 29 Dec 2026: 13 to 30 cm/s at the
// same 20 %, and tape width = speed x time under the bar gave 22-25 mm against the mat's line spacing.
#define ROAD_TAPE_MM       23.5f   // how wide a 2 cm tape looks to the bar
#define ROAD_TAPE_SENSORS  7       // crossed squarely: this many sensors on black
#define ROAD_TAPE_TRUST    0.6f    // weight of a new measurement against the speed so far
#define ROAD_MMPS_PER_PCT  12.0f   // speed guess, mm/s per %, until gridcal speed has measured it. From the robot
                                   // test of 29 Dec 2026: 2 cm tapes stayed under the bar for 70-130 ms at 20 %
// Speed calibration run: from the START pad below square 14, up the column. The bottom border
// is run-up only (the motors are still speeding up); then 3 timed lines (14/10, 10/6, 6/2:
// 2 gaps of GRID_PITCH_MM). Ends centred on square 2.
#define GRID_CAL_RUNUP_LINES 1
#define GRID_CAL_LINES     3
#define GRID_CAL_TIMEOUT_MS 15000
#define GRID_CAL_GAP_MAX_MS 5000   // no line this long during the run (speed not known yet): stop
#define GRID_CAL_MAX_SPREAD_PCT 10 // the 2 gaps must agree this closely (%)
#define GRID_MMPS_MIN      40      // sane measured speed, mm/s
#define GRID_MMPS_MAX      800

// ---------------------------------------------------------------- Ultrasonic (HC-SR04)
#define PIN_US_TRIG        15
#define PIN_US_ECHO        16      // 5 V sensor: needs a divider on ECHO
#define US_PERIOD_MS       60
#define US_MAX_CM          400

// ---------------------------------------------------------------- Touch: one TTP223 module (CHECK)
// TTP223 gives a clean digital output. Default module config = momentary, active HIGH.
#define TOUCH_PAD_COUNT    1
#define PIN_TOUCH          12
#define TOUCH_ACTIVE_HIGH  1       // 0 if the module's A-pad is bridged (active LOW)
#define TOUCH_DEBOUNCE_MS  30
#define TOUCH_LONGPRESS_MS 1500    // "My Programs" list: hold to run the selected program
#define TOUCH_TAP_MAX_MS   400     // robot idle: a press shorter than this is a tap
#define TOUCH_OPEN_GAP_MS  600     // (unused since Dec 2026: Block Coding opens from the menu only)
#define LAUNCHER_TIMEOUT_MS 30000  // "My Programs" without the app: back to the games after this idle time

// ---------------------------------------------------------------- Lift / tilt safety stop
// A running program is stopped when the robot is tilted more than LIFT_STOP_DEG (or turned
// upside down) WHILE its wheels are driving, for LIFT_STOP_MS. Uses the MPU6050 (not the
// IR sensors, which misread in sunlight). Tilting a robot whose wheels are still is fine.
#define LIFT_STOP_DEG      60
#define LIFT_STOP_MS       300
#define TOUCH_STOP_MS      2000    // running: hold to stop the program

// ---------------------------------------------------------------- Magnetometer
// Auto-detected on the I2C bus, in this order:
//   QMC5883P (0x2C, the Elxie board's chip), QMC5883L (0x0D), HMC5883L (0x1E).
#define MAG_QMCP_ADDR      0x2C
#define MAG_QMC_ADDR       0x0D
#define MAG_HMC_ADDR       0x1E
#define MAG_X_SIGN         (+1)    // flip so heading increases when the robot turns clockwise
#define MAG_Y_SIGN         (-1)    // measured on Elxie (compass log, Oct 2026)
#define MAG_HEADING_OFFSET 83.0f   // degrees: sensor mounting angle + local declination
                                   // (declination in Kerala is only ~1-2 deg; mounting matters more)
#define MAG_READ_EVERY     4       // read every N control ticks (25 Hz)
#define MAGNET_NEAR_LEVEL  25      // magnet strength 0..100 counted as "magnet near"
#define MAGNET_FULL_RATIO  2.0f    // field this many times the Earth's = strength 100
#define MAG_CAL_SPIN_SPEED 35      // % motor speed while self-calibrating
#define MAG_CAL_MS         6000    // spin time for compass calibration

// ---------------------------------------------------------------- Microphone
// Not fitted on the Elxie board: sound_level reads 0 and the "when loud sound"
// block is reported as unsupported to the app. Set a pin to enable.
#define PIN_MIC            -1
#define MIC_SAMPLES        16
#define MIC_PP_QUIET       60
#define MIC_PP_LOUD        1800
#define LOUD_DEFAULT       60

// ---------------------------------------------------------------- Battery
// Battery: measured by the game firmware's BatteryManager (BATT_* in src/config/BoardConfig.h).

// ---------------------------------------------------------------- Buzzer / LEDs
#define PIN_BUZZER         13      // passive piezo
#define NEOPIXEL_COUNT     30
#define NEOPIXEL_DEFAULT_BRIGHTNESS 30   // %, programs start here
#define NEOPIXEL_MAX_BRIGHTNESS     60   // %, hard cap: 30 LEDs at full white draw ~1.8 A

// ---------------------------------------------------------------- Remote (ESP-NOW, received by EspNowManager)
#define REMOTE_TIMEOUT_MS  500
// Remote: joystick (with push button) + 2 buttons. Bit positions in RemoteInputPacket.buttons.
#define REMOTE_BTN_A       0
#define REMOTE_BTN_B       1
#define REMOTE_BTN_STICK   2       // joystick push
#define REMOTE_STOP_HOLD_MS 800    // hold A + B together this long = stop program (always active)
#define REMOTE_B_STOP_MS   5000    // hold B alone this long = stop the running program (short B presses go to the program)

// ---------------------------------------------------------------- Safety
#define CLIFF_GUARD        0       // 1 = block driving toward a detected table edge. Off: it also blocked
                                   //     all motion when the robot was lifted or the bottom sensors misread.
#define EDGE_USE_DEPTH     0       // corner sensors are NOT used for the cliff guard (only bottom ones)
#define TURN_TIMEOUT_MIN_MS 1500


// ---------------------------------------------------------------- Block behaviours (CHECK on the robot)
#define SPIN_SPEED          55      // % for "spin"
#define ARC_INNER_RATIO     0.35f   // inner wheel speed / outer wheel speed in "drive in an arc"
#define UNTIL_OBSTACLE_CM   15      // "move until obstacle"
#define UNTIL_MAX_MS        30000   // safety timeout for "move until"
#define FOLLOW_KP           0.9f    // line following: steering per unit of line position
#define FOLLOW_JUNCTION_N   6       // this many of 8 sensors on black = junction
#define FOLLOW_MAX_MS       60000   // "follow the line until a junction" safety timeout
#define CORNER_RAW_THRESHOLD 4000   // corner IR raw ADC value meaning "object near" (from Elxie board file)
#define CORNER_ACTIVE_HIGH  1       // 1: raw rises when an object is near
#define PICKUP_DEBOUNCE_MS  300     // all 4 bottom sensors see no floor this long = picked up
#define TOUCH_EVENT_LONG_MS 800     // "when long-pressed" (running programs; 2 s still stops the program)
#define TOUCH_DOUBLE_GAP_MS 400     // max gap between the taps of a double tap
#define BATTERY_LOW_DEFAULT 20      // % for "when battery low"
// LED index groups for the turn-signal effects (0-based, from the Elxie board file)
#define LIGHTS_RIGHT_GROUP  { 6, 7, 8 }
#define LIGHTS_LEFT_GROUP   { 18, 19, 20 }
