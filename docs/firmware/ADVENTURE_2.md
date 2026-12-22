# Adventure 2 "Card Magic" (missions 2.1-2.6) on the robot

Branch `feat/adventure-2` (= `feat/grid-step` + `fix/card-order` + this). Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 4.

| Part | Where |
|---|---|
| Mission rules (portable C++, no hardware) | `firmware/robot/src/games/missions/adventure2.*` |
| Robot side: menu, cards, running the program, stars | `firmware/robot/src/blocks/card_magic.*` |
| Grid step (one square) and its calibration | `grid_step.*`, `grid.*`, [GRID_CALIBRATION.md](GRID_CALIBRATION.md) |
| PC tests | `bash firmware/robot/test_host/adventure2/run.sh` |

Status: built and host-tested; **not yet tried on the robot**. Needs a grid-calibrated robot (`CALIBRATE_GRID.bat`) and calibrated cards (`CALIBRATE_CARDS.bat`).

## How to play

1. Menu (remote stick left / right) → **Card Magic** → stick press.
2. Mission list: joystick up / down or tap the head = next; remote A, stick press or hold the head = choose; B = back to the menu. Each mission shows its best stars (`*`).
3. The face shows the mission and its goal. Put ELXIE on **square 14 facing up** (START pad below it) and place the pieces (cake 2, star 5, rock 10, target 7).
4. Feed action cards, up to **5**: Forward, Turn left, Turn right, Spin, Beep, Happy (Wait and Flash lights work too; Back is refused on the grid). **OOPS** removes the last card, **CLEAR** or STOP removes all.
5. **GO** card, head tap or remote A: ELXIE runs the cards. Forward = one grid square (29.5 cm), Left / Right = quarter turn (gyro), Spin = full turn.
6. ELXIE shows the result and the stars, then the cards are kept so the child can fix them (Oops) and try again. Put ELXIE back on 14 before each GO.

Stopping: head tap or remote B while it runs. Safety stops: remote A + B held, lifted / tilted while driving, the front edge sensors. A Forward that would leave the mat is not driven ("Oops! off the mat").

## Missions

Stars: **1** = win, **3** = win + bonus. The guide's second star ("finish it another way") is not defined per mission yet, so it is not awarded.

| Mission | Win (1 star) | Bonus (3 stars) |
|---|---|---|
| 2.1 Dance Party | 3+ cards run to the end | 5 cards |
| 2.2 Mix It Up | A dance run again with the same cards in a different order, and Oops used at least once in the mission | Two different dances (card sets) mixed |
| 2.3 Find the Cake | Ends on square 2 | The last card is Happy |
| 2.4 Guess Where! | ELXIE's secret program runs and the child answers "was your guess right?" (pat the head within 8 s = yes, no pat = no) | Guessed right for 2 different secret programs |
| 2.5 Catch the Star | Ends on square 5 with at least one turn | A second, different route to the star |
| 2.6 Dodge the Rock | Ends on square 7 and never entered square 10 | Needs the app (blocks editor): not here |

2.4 secret programs (rotate each run, all stay on the mat): Forward, Right, Forward (ends on 11); Forward, Forward, Left, Forward (5); Left, Forward, Right, Forward, Forward (5). Cards are refused in 2.4 ("just use GO").

A run only counts if every step finished: stopped by the child, a safety stop, a grid step that failed (no line, line too wide) or off the mat = no stars ("try again").

## Stars

Best stars per mission are saved on the robot in `/adv2.bin` (one set per robot, until child profiles and sync exist: P3). A better result is saved before the celebration; if the write fails the old stars stay and the face says "stars not saved!".

## Decisions taken here (to review)

- Missions are chosen in the robot menu, not with challenge cards (codes 16-31 stay free).
- Code 1 is printed **GO** (was START) and runs the cards in Card Coding too. STOP still clears.
- 2.2 "reordered" = same cards (same multiset), different order, compared with any dance run before in this visit to the mission. The bonus needs two different card sets mixed.
- 2.4 answer: pat = yes; no pat in 8 s or remote B = no. Both count as playing (win); only right guesses count for the bonus.
- No Adventure 1 gating, no Feed Me, no profiles yet: all six missions are open.
- Unlocks (passing 2.6 opens Adventure 3) are not implemented.

## Robot test checklist (supervised, on the mat)

1. Grid and cards calibrated (`grid?`, `cards?`).
2. 2.1: Spin, Beep, Happy, GO → "Great dance!" `*`. Five cards → `***`.
3. 2.3: Forward ×3, GO → stops centred on 2 → `*`; add Happy → `***`. Forward ×4 → stops on 2 and says "off the mat".
4. 2.5: Forward, Forward, Left, Forward → 5 `*`; then Left, Forward, Right, Forward, Forward → `***`.
5. 2.6: Right, Forward, Left, Forward, Forward → 7 `*`; Forward first → "Bump! Rock!".
6. 2.4: GO, pat within 8 s → `*`; next GO, pat → `***`.
7. 2.2: Beep, Spin, Happy, GO; Oops + re-order, GO → `*`.
8. Head tap during a run stops it; lift it while driving → "Put me down".
9. Power off and on: the list still shows the stars.
