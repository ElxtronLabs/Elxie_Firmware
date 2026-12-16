// Elxie hand remote (ESP8266 D1 Mini): every setting in one place.
// Change a setting here, never in the modules.
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------- firmware
#define REMOTE_FW_VERSION "2026.12.15"   // bump when the remote firmware changes

// ---------------------------------------------------------------- robot link
// REQUIRE_PAIRING 1: a never-paired remote controls no robot (no stray remote can drive
// someone else's robot). 0: a never-paired remote drives DEFAULT_ROBOT_MAC (development).
#define REQUIRE_PAIRING 1
#define DEFAULT_ROBOT_MAC {0x90, 0x70, 0x69, 0x14, 0xD4, 0x38}
#define SEND_PERIOD_MS 20        // joystick packet ~50 times a second
#define BATT_REPORT_MS 2000      // battery status to the robot
#define INFO_REPORT_MS 10000     // firmware/settings info to the robot ("ELXI")

// ---------------------------------------------------------------- pins
const uint8_t MUX_S0 = D5;       // 4051 mux select
const uint8_t MUX_S1 = D6;
const uint8_t MUX_S2 = D7;
const uint8_t MUX_COM = A0;      // mux output
const uint8_t PIN_SW = D3;       // joystick press
const uint8_t PIN_BTN1 = D1;     // front button  (robot: A)
const uint8_t PIN_BTN2 = D2;     // button under the joystick (robot: B)
const uint8_t PIN_MOTOR = D8;    // vibration motor
const int PWM_MAX = 1023;

// ---------------------------------------------------------------- mux channels
const uint8_t CH_X = 7;          // stick X
const uint8_t CH_Y = 5;          // stick Y
const uint8_t CH_BATT = 4;       // battery divider (100k / 100k)

// ---------------------------------------------------------------- joystick
// The robot expects: packet y above 512 = stick pushed forward, packet x above 512 = right.
// STICK_ROTATED 0: stick mounted straight (forward raises Y, right raises X) - the normal remote.
//               1: a stick mounted turned 90 degrees (forward lowers X, left raises Y).
// Check with the serial command "stick?" before changing it.
#define STICK_ROTATED 0
const int CENTRE_MAX_OFFSET = 120;  // power-on centre further off than this = stick was held: keep 512
const int STICK_DEAD = 150;         // dead zone (applied by the robot; reported by "stick?")

// ---------------------------------------------------------------- battery (one 18650 cell)
// cell+ --100k-- mux ch4 --100k-- GND, mux COM -> D1 Mini A0 (A0 pin 3.2 V = raw 1023).
// Measured on the Elxie remote (Oct 2026): no loading of the divider by A0 is visible
// (cell 3.92 V on the meter, firmware 4.03 V with plain x2), so A0_LOAD = 0, and
// BATT_CAL = 3.92 / 4.03 corrects the ESP8266 ADC's gain.
const float BATT_R_TOP = 100000.0f;    // battery side
const float BATT_R_BOTTOM = 100000.0f; // to GND
const float A0_LOAD = 0.0f;            // 0 = no loading (measured); 320000 if A0 loads the divider
const float A0_FULL_SCALE_V = 3.2f;    // A0 pin volts at raw 1023
const float BATT_CAL = 0.972f;         // multimeter / reading (3.92 V meter / 4.03 V reading, Oct 2026)
// Percent: straight line on the CELL voltage (Oct 2026): 4.10 V = 100 %, 3.65 V = 0 %
const uint16_t BATT_FULL_MV = 4100;
const uint16_t BATT_EMPTY_MV = 3650;

// ---------------------------------------------------------------- robot -> remote alerts
#define ALERT_OK 0
#define ALERT_OBSTACLE 1
#define ALERT_DROP 2

// ---------------------------------------------------------------- packets
// MUST match the robot byte-for-byte (robot: src/communication/EspNowProtocol).
typedef struct __attribute__((packed)) {
  int16_t x;     // 0..1023, 512 = centre, higher = right
  int16_t y;     // 0..1023, 512 = centre, higher = forward
  uint8_t btn1;  // front button
  uint8_t btn2;  // button under the joystick
  uint8_t sw;    // joystick press
} CommandPacket;  // 7 bytes

typedef struct __attribute__((packed)) {
  uint8_t alert;
} FeedbackPacket;  // 1 byte
