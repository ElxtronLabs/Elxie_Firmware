# Game Guide review (21 Dec 2026)

Review of [ELXIE Game Guide From Unboxing to Level 22](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) (22 missions, 4 lands) against the printed mat, the current code cards and the robot firmware. These are findings and open decisions, not approved changes.

## 1. Mat (decided)

Measured on the printed mat: white squares 27.5 cm, black lines 2 cm.

| Measure | Value |
|---|---|
| One square, centre to centre (one Forward) | 29.5 cm |
| Grid, outer edge to outer edge | 120 cm |
| Grid, line middle to line middle | 118 cm |
| 3 squares (mission 2.3) | 88.5 cm |
| Forwards possible from start square 14 | 3 (14 → 10 → 6 → 2) |

Squares are numbered 1-16; ELXIE starts on 14 facing up. The Adventure 2 layouts fit: cake (2.3) = 2, star (2.5) = 5, rock (2.6) = 10, target (2.6) = 7; both 2.5 routes and the 2.6 example route are valid.

Firmware consequences:

- Forward = drive until the line sensors cross the next 2 cm line, then roll a fixed distance (depends on sensor bar to wheel axle, to be measured) so ELXIE stops centred in the square. Re-syncing on each line stops drift adding up.
- The 2 cm line is under the sensors for about 0.1 s at normal speed: enough at the current sampling rate.
- Crossing the outer border means "off the mat": show a face instead of driving on.
- Sensors: 8 line sensors underneath (ch 0-7), 6 card-slot sensors (ch 14, 8, 10, 12, 13, 11) and 2 front edge sensors (ch 9, 15). The guide said 7 line sensors (corrected). Drop detection works at the front only, with none at the rear or sides.
- Adventure 2 therefore depends on the downward line sensors (introduced to the child only in Adventure 4), including the open sunlight / edge sensor question.

Constants: `GRID_SQUARE_MM`, `GRID_LINE_MM`, `GRID_PITCH_MM` in `firmware/robot/src/blocks/blocks_config.h` (not used yet).

## 2. Cards

| Game Guide | Current cards (CODE_CARDS.md) |
|---|---|
| Forward, Turn left, Turn right, Spin, Beep, Happy | Same, plus Back, Wait, Flash lights (not in the guide) |
| Go | START (1), probably a rename |
| No Stop card (head pad stops a run) | STOP (2) |
| Oops, Clear, 2 profile cards | 14, 15, 12, 13 (printed, not handled yet) |
| 18 challenge cards (2.1-4.7), 3 speed cards, family challenge cards | None yet |

Code budget: 5 data bits + parity = 32 codes at most. The guide needs 6 instructions + 3 control + 2 profile + 3 speed + 18 challenge = 32, before family challenge cards or a second 2.4 secret program. Options:

- longer strip (more cells, needs a new slot),
- one challenge card per land and the mission chosen on ELXIE,
- family cards reusing codes after the Licence.

## 3. Contradictions in the guide

1. **Profile cards on day one.** Adventure 1 has no cards and Feed Me is where the child discovers that a card is an instruction, but profile cards are in the box and linked at setup. Inserting one daily spoils the discovery. Alternative: choose the profile with the remote or head pad until Feed Me.
2. **★★ "finish it another way"** is not defined per mission, and often cannot be checked by ELXIE (1.1, 3.1). Some ★★★ bonuses are already "another way" (2.5, 4.4).
3. **★★★ "printed on the challenge card"**, but Adventure 1 has no challenge cards: bonuses must be shown on the face or the map.
4. **Mission 2.2:** "the challenge card includes a deliberately wrong card": a card cannot contain a card; probably the printed example shows a wrong step.
5. **"Missions inside an adventure are open"** vs Adventure 1, where ELXIE introduces each mission: Adventure 1 is effectively linear.
6. **Adventure 3 challenge cards are in the Feed Me pouch**, so they will be inserted early ("not yet!" handles it); move them to the envelope or state that this is intended.
7. **Mission 4.6 smaller circle:** printed on the mat or made from the template?
8. **"Dance" in Free Drive:** no way to trigger it with only the joystick is described.
9. **Calibration card** is not mentioned: factory step or parent setup?

## 4. Firmware and app work implied

- Game state on the robot per profile: progress, stars, unlocks, passport stages; persisted and synced to the app.
- About 18 different win / bonus checks: joystick history (1.1, 1.2), Bat Ears + IMU bump (1.3), distance and smooth slowing (1.4), grid-line stops and 90° turns (Adventure 2), gyro lap counting and "lost" detection (Adventure 4).
- Today's menu-only Card Coding and Block Coding are replaced by locked progression; block coding only after the Licence.
- The 2.6 program must be kept for 3.3 (shown back as blocks); 2.4 secret programs stored on the robot.
- App to robot path for 3.3-3.5 ("connects automatically"): cloud over Wi-Fi or Bluetooth from the browser (Web Bluetooth does not work on iPhone).
- Head touch pad for "pat to confirm" and starting road missions.

## 5. Decisions needed

| # | Decision | Status |
|---|---|---|
| 1 | Grid size | Decided: 27.5 cm squares, 2 cm lines, 29.5 cm pitch |
| 2 | Card code budget for 32+ codes | Open |
| 3 | Final card list (drop Back, Wait, Flash lights, STOP; START → Go?) | Open |
| 4 | Profile selection without spoiling Feed Me | Open |
| 5 | ★★ rule per mission | Open |
| 6 | App to robot connection | Open |
| 7 | Guide's own open items: mission starts, celebrations, printed Licence, edge sensors in sunlight | Open |
