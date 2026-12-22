# Code cards and Card Coding

Branch `feat/card-reader`. Code: `firmware/robot/src/blocks/card_reader.*`, `card_coding.*`, `card_program.*`. Settings: `blocks_config.h` (section "Code-card slot"). Printable cards: `Elxie_Code_Cards.pdf`.

## How a card is read

Six TCRT5000 sensors in the slot read a 6-cell black/white strip on the card's short edge (7 mm per cell).

| Cell on the card (top to bottom) | b0 | b1 | b2 | b3 | b4 | P |
|---|---|---|---|---|---|---|
| Mux channel (normal slot) | 14 | 8 | 10 | 12 | 13 | 11 |
| Mux channel (mirrored slot) | 11 | 13 | 12 | 10 | 8 | 14 |

**Mirrored slots.** Some robots' slots are built mirror-image, so the strip is read in reverse. First seen on robot `…16:FB:C8` (22 Dec 2026): every card read backwards (Forward W W B B B W read as W B B B W W, code 17), while robot `…16:CB:98` reads normally. Each robot finds its own direction in step 4 of `CALIBRATE_CARDS.bat` (Forward card in the slot) and saves it with its lines in `/cardcal.bin`. A robot never calibrated for direction reads normally.

- White cell = 1. The card code is b0..b4 (0-31). P makes the number of white cells odd, so an empty slot (all black) and an all-white card never count, and any single misread cell is caught.
- The slot is read 50 times a second. A card counts when it reads the same valid code for 150 ms. It counts once: the slot must be empty again before the next card counts.
- A card that still reads wrong after 0.7 s gives "Try again" once. Pushing it in properly still counts.
- A cell is white when its reading is below the cell's line: 800 by default. White cells read about 150-200; black cells 1200-3700 (lighter next to a white cell); the empty slot 1650-2850. `CALIBRATE_CARDS.bat` measures the empty slot, the white end and the black end of the calibration card, puts each line a quarter of the way from white to the lower of black / empty, then (step 4) reads the Forward card to find the slot direction.

## Cards

| Code | Card | What it does |
|---|---|---|
| 1 | START card coding | Nothing (reserved). Card Coding opens from the menu |
| 2 | STOP card coding | Clears the steps (you stay in Card Coding) |
| 3 | Forward | Drive forward at 50 % for 1 s |
| 4 | Back | Drive backward at 50 % for 1 s |
| 5 | Turn left | Turn left 90° (gyro) |
| 6 | Turn right | Turn right 90° (gyro) |
| 7 | Spin | Turn right 360° |
| 8 | Wait | Wait 1 s |
| 9 | Beep | Beep |
| 10 | Flash lights | Blink the lights white for 1 s |
| 11 | Happy | Happy reaction (face, sound) |

Codes 0 and 12-31 are free for future cards (games, more actions).

## Card Coding

The robot's main menu (remote: stick left / right, stick press = select) is: Games, Free Ride, Block Coding, Card Coding. Block Coding and Card Coding open only from this menu. Double-tapping the touch pad does nothing any more (holding it still pets Elxie), and cards do nothing outside Card Coding.

1. Choose **Card Coding** in the menu: the face shows "Card Coding".
2. Put in action cards one by one (take each one out before the next). The face shows each new step, for example "3 Turn left". Max 20 steps.
3. Touch the head pad, or press remote A (or the stick): the robot runs the steps, showing each one as it goes, then "Done!". Touch or press again to stop.
4. The STOP card clears the steps.
5. Remote B goes back to the menu. The steps are kept until the robot is switched off, so a child can come back and continue.

- Cards are ignored while the steps run.
- Petting and the 2-second touch stop are off in Card Coding (one touch stops). Remote A + B held together and the lift / tilt stop still work.
- If the app opens its Blocks page, Card Coding ends.
- The steps become a normal Blocks program in RAM (not saved in a slot) and run on the Blocks VM.

## What changed for the moved sensors

- Blocks: "table edge" and "picked up" blocks never trigger; "object near" works only at the front corners (C1 ch 9, C2 ch 15).
- Games: the rear obstacle flags are always false (Inverted Drive no longer blocks backing up), and the pit flag in app telemetry is always false.

## USB serial commands (115200 baud)

| Command | What it does |
|---|---|
| `cardtest` | Live print 4 times a second: raw value and W/B of each cell (with the channel that reads it on this robot), and the decoded card. Send again to stop. |
| `calcards` | Serial-monitor calibration, 5 s per step: empty slot, all-white card, all-black card. Prints and saves the lines. (`CALIBRATE_CARDS.bat` does the same with Enter between steps.) |
| `calcard empty` / `white` / `black` / `save` | The steps `CALIBRATE_CARDS.bat` sends (1 s measurement each, then save). Saving keeps the slot direction. |
| `calcard orient` | Forward card fully in the slot: finds whether this slot reads normally or mirrored and saves it (`CALCARDS ORIENT OK slot mirrored`). Needs a calibration first. |
| `cards?` | Prints the saved white/black lines per sensor, whether they are calibrated, and the slot direction. |
| `irstream on` / `off` | Streams all 16 IR channels 20 times a second for the IR test page (`IR v0,...,v15 cells code`). |
| `irinfo?` | Prints the IR channel map and card lines (used by the IR test page). |

Every card that goes in is also logged: `[Cards] slot reads b0..P WWBWBB -> code 11 Happy`.

## Test checklist

1. `cardtest`, empty slot: all six cells `B`, "empty".
2. Each card: the cells match the card, top to bottom; code and name are right.
3. `CALIBRATE_CARDS.bat`: CARDS_RESULT=OK, and the action cards read right in its check.
4. Home screen: a Forward card does nothing; double tap does nothing; holding the pad pets Elxie.
5. Menu: four icons; Block Coding opens the saved programs, remote B comes back.
6. Menu → Card Coding; Forward, Turn right, Beep, Happy: the face shows each step.
7. Touch: the robot runs all four steps, then "Done!". Remote A runs them again; pressing again stops.
8. Lift the robot during a Forward step: "Put me down", program stops.
9. STOP card: "Cleared". Remote B: back to the menu; open Card Coding again: the steps are back.
10. Free Ride and each game still work; Blocks programs from the app still run.
