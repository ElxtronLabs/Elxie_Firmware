#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include <stdint.h>
#include <stddef.h>

// ========================================
// DEVICE CONFIGURATION
// ========================================
#define DEVICE_NAME "ELXIE"
#define FIRMWARE_VERSION "3.0.0"
#define ROBOT_FW_DATE "2026.12.15" // printed at start; bump with every firmware change (remote: REMOTE_FW_VERSION)

// ========================================
// MOTOR DRIVER (TB6612FNG) PINS & DEFAULTS
// ========================================
#define PIN_STBY 14
#define PIN_PWMA 18
#define PIN_AIN1 19
#define PIN_AIN2 20
#define PIN_PWMB 21
#define PIN_BIN1 47
#define PIN_BIN2 48

// Wheel direction. Motor A = RIGHT wheel, motor B = LEFT wheel.
// Set to 1 if that wheel turns backwards when driven forward. Used by
// RC, the pet moves (MotorController) and Elxie Blocks (src/blocks/motors.cpp).
// Oct 2026 robots: the left motor is wired reversed (Forward made the robot spin left).
#define MOTOR_A_INVERT 0
#define MOTOR_B_INVERT 1 // left wheel: 1 = forward on this robot (checked with dirtest, 15 Dec 2026)

constexpr int DEFAULT_SPEED = 180;

// Free Ride (RC) collision stop, front ultrasonic sensor only (no IR):
// at or below RC_OBSTACLE_STOP_CM (2 readings in a row) the robot will not drive forward;
// reversing and turning on the spot still work. Released after RC_OBSTACLE_CLEAR_READINGS
// readings in a row above RC_OBSTACLE_CLEAR_CM (single "no echo" blips do not release it).
#define RC_OBSTACLE_STOP_CM 15
#define RC_OBSTACLE_CLEAR_CM 20
#define RC_OBSTACLE_CLEAR_READINGS 5 // clear readings in a row (> CLEAR_CM or no echo) to lift the stop
// On each new obstacle the robot first backs up by itself, once (no rear sensor: keep it short)
#define RC_OBSTACLE_BACKOFF_MS 600
#define RC_OBSTACLE_BACKOFF_SPEED 150 // 0..255

// Straight-line hold (gyro), used by Free Ride and app driving (MotorController).
// While both wheels are asked for the same speed, the gyro keeps the heading: no more slow
// drift to one side. Elxie Blocks has its own heading hold (HEADING_HOLD_KP in blocks_config.h).
// Both depend on IMU_YAW_SIGN in src/blocks/blocks_config.h: check it with "yawtest" over USB.
#define DRIVE_HOLD_ENABLE 1
#define DRIVE_HOLD_KP 3.0f       // PWM (of 255) per degree of heading drift
#define DRIVE_HOLD_MAX 40        // largest correction, PWM
#define DRIVE_HOLD_MIN_PWM 60    // slower than this the hold is off
#define DRIVE_HOLD_GIVEUP_DEG 30 // drift larger than this = something is wrong: hold switches off

// Per-wheel trim (1.00 = no change), separate for forward and backward, because cheap gear
// motors often differ in one direction only. Lower the faster wheel: "drivetest" over USB
// shows which way the robot pulls without the gyro hold.
#define MOTOR_TRIM_LEFT_FWD 1.00f
#define MOTOR_TRIM_RIGHT_FWD 1.00f
#define MOTOR_TRIM_LEFT_REV 1.00f
#define MOTOR_TRIM_RIGHT_REV 1.00f

// Joystick feel in Free Ride / app driving: turning strength at full speed (1.0 = as strong as
// standing still). Lower = gentler steering while driving fast, full spin on the spot.
#define RC_TURN_AT_SPEED 0.5f
#define RC_SPEED_SCALE 0.70f // Free Ride joystick driving: 70 % of full speed (Dec 2026: 30 % slower)

// Input watchdogs: if the joystick was held and no new input arrives for this long, the robot
// treats it as "stick released" and stops (lost radio packet, lost app "stop" message).
#define INPUT_TIMEOUT_REMOTE_MS 300 // the remote sends ~50 times a second

// App control (contracts/product/FREE_RIDE.md §4, §5). The app repeats drive frames every 50-100 ms.
#define MOTION_APP_LEASE_MS 300      // no valid drive frame for this long = stick released, motors stop
#define MOTION_SESSION_IDLE_MS 10000 // app owns control but sends nothing for this long: control goes back

// ========================================
// SONAR (HC-SR04) PINS
// ========================================
#define PIN_TRIG 15
#define PIN_ECHO 16

// ========================================
// I2C BUS PINS & DEVICE ADDRESSES
// ========================================
#define PIN_SDA 8
#define PIN_SCL 9

#define ADDR_MPU6050 0x68
#define ADDR_QMC5883P 0x2C
#define ADDR_OLED 0x3C

#define OLED_WIDTH 128
#define OLED_HEIGHT 64

// ========================================
// MULTIPLEXER (CD4067) PINS & CHANNELS
// ========================================
#define PIN_MUX_S0 4
#define PIN_MUX_S1 5
#define PIN_MUX_S2 6
#define PIN_MUX_S3 17
#define PIN_MUX_SIG 1

#define MUX_CH_C1 9
#define MUX_CH_C2 15
// Mux channels 8, 10-14 belong to the code-card slot (blocks/card_reader).

#define IR_OBSTACLE_THRESHOLD 4000

// ========================================
// TOUCH SENSOR (TTP223) PIN
// ========================================
#define PIN_TOUCH 12

// ========================================
// BATTERY SENSE PIN & THRESHOLDS
// ========================================
#define PIN_BATTERY 7
// 2 x 18650 in series (8.4 V full, 6.6 V empty). Divider: pack+ --100k-- GPIO7 --47k-- GND,
// so the pin sees pack x 47/147 (meter, Oct 2026: pack 7.72 V, GPIO7 2.47 V).
// Percent: Li-ion curve on the per-cell voltage (pack / 2).
#define BATT_CELLS 2
#define BATT_R_TOP_OHM 100000.0f   // battery side
#define BATT_R_BOTTOM_OHM 47000.0f // to GND
#define BATT_CAL 1.000f            // multimeter / reading, if a robot reads off
#define BATT_WARN_PCT 35
#define BATT_CLEAR_PCT 40
#define BATT_SAMPLE_MS 2000UL
#define BATT_ALERT_PERIOD_MS 60000UL

// ========================================
// BUZZER PIN & FREQUENCY
// ========================================
#define PIN_BUZZER 13
#define BUZZER_FREQ 2000

// ========================================
// NEOPIXEL STRIP CONFIGURATION & REGIONS
// ========================================
#define PIN_STRIP 10
#define NUM_STRIP_PIXELS 30

constexpr uint8_t RIGHT_PIXELS[] = {6, 7, 8};
constexpr uint8_t FRONT_PIXELS[] = {27, 28};
constexpr uint8_t LEFT_PIXELS[] = {18, 19, 20};
constexpr uint8_t BACK_PIXELS[] = {13, 12};

#define RIGHT_PIXEL_COUNT (sizeof(RIGHT_PIXELS) / sizeof(RIGHT_PIXELS[0]))
#define FRONT_PIXEL_COUNT (sizeof(FRONT_PIXELS) / sizeof(FRONT_PIXELS[0]))
#define LEFT_PIXEL_COUNT (sizeof(LEFT_PIXELS) / sizeof(LEFT_PIXELS[0]))
#define BACK_PIXEL_COUNT (sizeof(BACK_PIXELS) / sizeof(BACK_PIXELS[0]))

// ========================================
// ENCODER PINS
// ========================================
#define PIN_ENC_LEFT 39
#define PIN_ENC_RIGHT 40

// ========================================
// ESP-NOW CONFIGURATION
// ========================================
// 1 = a robot that was never paired ignores every remote (pair each set at the factory
//     with PAIR_ROBOT_AND_REMOTE.bat). Stops one stray remote driving someone else's robot.
// 0 = an unpaired robot listens to REMOTE_MAC below (development only).
#define REMOTE_REQUIRE_PAIRING 1
constexpr uint8_t REMOTE_MAC[6] = {0x18, 0xfe, 0x34, 0xf5, 0xe8, 0x66};

#endif // BOARD_CONFIG_H
