# Elxie Circuit Pinout

Elxtron Labs · 21 Nov 2026 · Source: the firmware config files listed below

## Wiring overview

Each unit has one controller, and every part wires straight to it: an ESP32-S3 in the robot and a Wemos D1 Mini in the remote. The two talk only by radio (ESP-NOW); there is no wire between them.

```
ROBOT                                    (ESP32-S3 GPIO numbers)
┌─────────────────────────┐         ┌──────────────────┐         ┌─────────────────────────┐
│ TB6612FNG motor driver  │         │                  │         │ I2C: SDA 8, SCL 9       │
│ Right: PWMA 18, AIN 19/20├────────┤                  ├─────────┤ OLED 0x3C               │
│ Left:  PWMB 21, BIN 47/48│        │                  │         │ MPU6050 0x68            │
│ STBY 14                 │         │                  │         │ QMC5883P 0x2C           │
└─────────────────────────┘         │                  │         └─────────────────────────┘
┌─────────────────────────┐         │     ESP32-S3     │         ┌─────────────────────────┐
│ CD4067 mux, 16 IR       ├─────────┤  16 MB flash,    ├─────────┤ NeoPixel strip          │
│ S0-S3: 4, 5, 6, 17      │         │  no PSRAM        │         │ DIN 10, 30 LEDs         │
│ SIG: 1 (ADC)            │         │  ESP-NOW + BLE   │         └─────────────────────────┘
└─────────────────────────┘         │  USB serial:     │         ┌─────────────────────────┐
┌─────────────────────────┐         │  UART0 43/44     ├─────────┤ TTP223 touch pad: 12    │
│ HC-SR04 ultrasonic      ├─────────┤  3.3 V logic     │         └─────────────────────────┘
│ TRIG 15, ECHO 16 (div.) │         │                  │         ┌─────────────────────────┐
└─────────────────────────┘         │                  ├─────────┤ Piezo buzzer: 13 (PWM)  │
┌─────────────────────────┐         │                  │         └─────────────────────────┘
│ 2 x 18650, divider      ├─────────┤                  │         ┌ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ┐
│ 100k / 47k to GPIO 7    │         │                  ├ ─ ─ ─ ─   Wheel encoders 39 / 40
└─────────────────────────┘         └────────┬─────────┘         │ (reserved, unused)      │
                                             ┆                   └ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ┘
                                             ┆ ESP-NOW (radio, no wire)
REMOTE                                       ┆                    (D1 Mini pin names)
┌─────────────────────────┐         ┌────────┴─────────┐         ┌─────────────────────────┐
│ CD4051 mux              │         │  Wemos D1 Mini   │         │ Buttons                 │
│ S0-S2: D5, D6, D7       ├─────────┤  ESP8266         ├─────────┤ A: D1, B: D2, stick: D3 │
│ COM: A0                 │         │  3.3 V logic     │         │ Pull-ups, LOW = pressed │
│ X ch 7, Y ch 5, batt 4  │         │                  │         └─────────────────────────┘
└─────────────────────────┘         │                  │         ┌─────────────────────────┐
┌─────────────────────────┐         │                  ├─────────┤ Vibration motor: D8 PWM │
│ 18650 + TP4056          │  5V pin │                  │         └─────────────────────────┘
│ 100k / 100k to mux ch 4 ├─────────┤                  │
└─────────────────────────┘         └──────────────────┘
```

## Robot pin map (ESP32-S3)

The robot uses 20 GPIOs plus 2 reserved for wheel encoders. Every value below is from `firmware/robot/src/config/BoardConfig.h` and `firmware/robot/src/blocks/blocks_config.h`.

| GPIO | Signal | Connects to | Direction | Notes |
| --- | --- | --- | --- | --- |
| 1 | MUX_SIG | CD4067 common (SIG) | Analog in (ADC1_CH0) | Reads the 16 IR sensors one at a time |
| 4 | MUX_S0 | CD4067 S0 | Out | Channel select bit 0 |
| 5 | MUX_S1 | CD4067 S1 | Out | Channel select bit 1 |
| 6 | MUX_S2 | CD4067 S2 | Out | Channel select bit 2 |
| 7 | BATTERY | Battery divider midpoint | Analog in (ADC1) | Pack x 47/147 (100k top, 47k bottom) |
| 8 | SDA | I2C bus: OLED, MPU6050, QMC5883P | I/O | 400 kHz |
| 9 | SCL | I2C bus | Out | 400 kHz |
| 10 | STRIP | NeoPixel strip DIN (30 LEDs) | Out | |
| 12 | TOUCH | TTP223 OUT | In | Digital, debounced in firmware |
| 13 | BUZZER | Passive piezo | Out (PWM tone) | 2 kHz default beep |
| 14 | STBY | TB6612FNG STBY | Out | High = motors enabled |
| 15 | TRIG | HC-SR04 TRIG | Out | Pinged every 60 ms |
| 16 | ECHO | HC-SR04 ECHO | In | 5 V sensor: needs a divider on ECHO |
| 17 | MUX_S3 | CD4067 S3 | Out | Channel select bit 3 |
| 18 | PWMA | TB6612FNG PWMA | Out (PWM) | Motor A = right wheel |
| 19 | AIN1 | TB6612FNG AIN1 | Out | Also the S3's native USB D- |
| 20 | AIN2 | TB6612FNG AIN2 | Out | Also the S3's native USB D+ |
| 21 | PWMB | TB6612FNG PWMB | Out (PWM) | Motor B = left wheel |
| 39 | ENC_LEFT | Left wheel encoder | In | Reserved: defined, not used by the firmware yet |
| 40 | ENC_RIGHT | Right wheel encoder | In | Reserved: defined, not used by the firmware yet |
| 47 | BIN1 | TB6612FNG BIN1 | Out | |
| 48 | BIN2 | TB6612FNG BIN2 | Out | |

**Motor direction:** the left motor is wired reversed, so `MOTOR_B_INVERT 1` flips it in software. IN1 high means forward on each wheel after that correction.

**LED strip regions:** right side LEDs 6-8, front 27-28, left 18-20, back 12-13 (numbered from 0 along the strip).

## Robot I2C bus

Three devices share one I2C bus on GPIO 8 (SDA) and GPIO 9 (SCL) at 400 kHz.

| Device | Address | Fallback the firmware also tries | Purpose |
| --- | --- | --- | --- |
| SSD1306 OLED, 128x64 | 0x3C | - | Face, menu, Free Ride screen |
| MPU6050 | 0x68 | 0x69 (AD0 pulled high) | Tilt, lift, shake, turn rate |
| QMC5883P compass | 0x2C | 0x0D (QMC5883L), 0x1E (HMC5883L) | Heading, magnet detection |

The MPU6050 is mounted turned 90 degrees, so pitch and roll are swapped in software (`IMU_SWAP_PITCH_ROLL 1`). Any add-on on the I2C header must avoid these three addresses.

## Robot IR multiplexer (CD4067, 16 channels)

All 16 IR reflectance sensors reach the ESP32-S3 through one CD4067: the firmware sets S0-S3 (GPIO 4, 5, 6, 17), waits 6 µs, then reads SIG on GPIO 1. The IR emitters have no control pin; they are always on.

| Mux channel | Sensor | Group | Faces |
| --- | --- | --- | --- |
| 0 | Line 1 (leftmost) | Line array | Floor |
| 1 | Line 2 | Line array | Floor |
| 2 | Line 3 | Line array | Floor |
| 3 | Line 4 | Line array | Floor |
| 4 | Line 5 | Line array | Floor |
| 5 | Line 6 | Line array | Floor |
| 6 | Line 7 | Line array | Floor |
| 7 | Line 8 (rightmost) | Line array | Floor |
| 8 | Card slot, cell b1 (was edge front-right) | Card reader | Card |
| 9 | Corner C1, front-left | Obstacle | Outward |
| 10 | Card slot, cell b2 (was edge front-left) | Card reader | Card |
| 11 | Card slot, cell P (was corner C3, rear-left) | Card reader | Card |
| 12 | Card slot, cell b3 (was edge rear-left) | Card reader | Card |
| 13 | Card slot, cell b4 (was edge rear-right) | Card reader | Card |
| 14 | Card slot, cell b0 (was corner C4, rear-right) | Card reader | Card |
| 15 | Corner C2, front-right | Obstacle | Outward |

Six sensors (TCRT5000; measured on robot `…FB:C8`: 37 mm from first to last centre, i.e. 7.4 mm apart, about 9 mm above the slot bottom) were moved into the code-card slot because sunlight made them trigger falsely. Seen from the front of the slot, right to left: ch 11, 13, 12, 10, 8, 14 (P, b4, b3, b2, b1, b0). The firmware no longer uses them for table edges, "picked up" or rear obstacles. See [docs/firmware/CODE_CARDS.md](../firmware/CODE_CARDS.md).

The firmware marks the left-to-right order of line channels 0-7 as "CHECK order": confirm it on the board before relying on it. A corner sensor reports an obstacle when its reading drops below 4000.

## Robot power and battery sense

The robot runs on two 18650 cells in series (2200 mAh): 8.4 V full, 6.6 V empty.

```
Pack + ──── 100 kΩ ────┬──── 47 kΩ ──── GND
                       │
                     GPIO 7  (sees pack × 47/147: 2.69 V at 8.4 V, 2.11 V at 6.6 V)
```

| Item | Value |
| --- | --- |
| Divider | 100 kΩ pack side, 47 kΩ to GND |
| Meter check (Oct 2026) | Pack 7.72 V, GPIO 7 2.47 V |
| Reading | 16 samples, smoothed, ESP32 calibrated ADC; percent from a Li-ion curve on pack / 2 |
| Low-battery beep | 35 % and below, clears above 40 % |
| Recommended | 100 nF from GPIO 7 to GND: the divider is high impedance |

The firmware does not describe the regulators that make the 3.3 V and 5 V rails, or how the pack is charged. Those need to come from the board schematic.

## Remote pin map (Wemos D1 Mini, ESP8266)

The remote uses 8 pins. Values are from `firmware/remote/src/REMOTE_espnow.ino`.

| D1 Mini pin | ESP8266 GPIO | Signal | Connects to | Direction | Notes |
| --- | --- | --- | --- | --- | --- |
| A0 | ADC | MUX_COM | CD4051 common (COM) | Analog in | 0 to 3.2 V reads 0 to 1023 (the board's own A0 divider) |
| D1 | 5 | BTN1 | Button A (front) | In, pull-up | Pressed = LOW |
| D2 | 4 | BTN2 | Button B (under the joystick) | In, pull-up | Pressed = LOW |
| D3 | 0 | SW | Joystick press | In, pull-up | Boot pin: don't hold the stick in while switching on |
| D5 | 14 | MUX_S0 | CD4051 A (S0) | Out | Channel select bit 0 |
| D6 | 12 | MUX_S1 | CD4051 B (S1) | Out | Channel select bit 1 |
| D7 | 13 | MUX_S2 | CD4051 C (S2) | Out | Channel select bit 2 |
| D8 | 15 | MOTOR | Vibration motor driver | Out (PWM 0-1023) | Boot pin: must stay LOW at power-on |

Pairing is done by holding A + B (D1 + D2) while switching on, which is safe for booting. Free pins: D0, D4 (on-board LED), TX and RX.

## Remote multiplexer (CD4051) and power

The ESP8266 has one analog input, so a CD4051 (8 channels) shares A0 between the joystick and the battery.

| CD4051 channel | Signal | Notes |
| --- | --- | --- |
| 0, 1, 2, 3, 6 | Free | Available for more analog inputs |
| 4 | Battery divider midpoint | Cell + ─ 100 kΩ ─ ch 4 ─ 100 kΩ ─ GND |
| 5 | Joystick Y | Centre about 512, dead zone 150 |
| 7 | Joystick X | Centre about 512, dead zone 150 |

**Power:** one 18650 cell (3.7 V, 2200 mAh) feeds the D1 Mini's 5V pin, with a TP4056 charger in parallel. Battery percent is a straight line from 3.65 V (0 %) to 4.10 V (100 %), with `BATT_CAL 0.972` from a meter check.

**Caution:** the D1 Mini's own USB port also drives the 5V pin, so plugging USB into the D1 Mini with the cell fitted pushes about 4.7 V into the cell. Charge only through the TP4056 until a diode or switch is added.

## Free pins, expansion headers and wiring cautions

### Robot GPIOs not used by the firmware

| GPIO | Free to use? | Why |
| --- | --- | --- |
| 2, 11, 38, 41, 42 | Yes | No special role at boot (41 and 42 are JTAG pins, unused) |
| 0, 3, 45, 46 | Avoid | Strapping pins: they set the boot mode at power-on |
| 43, 44 | No | UART0 TX/RX: USB serial for flashing, logs and factory commands |
| 26-32 | No | Connected to the module's flash chip |
| 33-37 | Check the module | Free on some ESP32-S3 modules, used by flash/PSRAM on others |
| 39, 40 | Reserved | Wheel encoders (defined in BoardConfig.h) |

**Expansion headers:** the firmware defines no pins for the UART, I2C and SPI headers yet. The I2C header should share GPIO 8 / 9; the UART and SPI header pins need to come from the board schematic.

### Wiring cautions

- **Ultrasonic ECHO (GPIO 16):** the HC-SR04 outputs 5 V; the ESP32-S3 pins take 3.3 V. Keep a divider on ECHO.
- **GPIO 19 / 20:** used for motor A (AIN1 / AIN2), so the S3's native USB can't be used; flashing goes through UART0.
- **Battery sense (GPIO 7):** add 100 nF to GND for a steadier reading.
- **Remote D3 and D8:** boot pins. Don't hold the stick in at power-on, and keep the vibration driver from pulling D8 high.
- **Remote USB:** charge through the TP4056 only (see Remote power above).
