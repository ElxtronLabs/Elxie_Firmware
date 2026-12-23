# Adventure 2 "Card Magic" (missions 2.1-2.6)

Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 4. Engine: [MISSION_ENGINE.md](MISSION_ENGINE.md).

| Part | Where |
|---|---|
| Rules of the six missions (pure C++) | `firmware/robot/src/games/missions/adventure2/Adventure2Rules.*` |
| The missions in the engine (one class for 2.1-2.6) | `adventure2/Mission2xCardMagic.*`, `adventure2/Adventure2.*`, registered in `MissionRunner` |
| Robot side: cards, running programs on the grid | `firmware/robot/src/blocks/card_magic.*` |
| Menu | `firmware/robot/src/core/LocalMenu.cpp` (Games -> Adventure 1 / Adventure 2) |
| Grid step and its calibration | `grid_step.*`, `grid.*`, [GRID_CALIBRATION.md](GRID_CALIBRATION.md) |
| Tests | `bash firmware/robot/test_host/missions/run.sh` (`test_adventure2.cpp`) |

Status (2026-12-22): implemented and host-tested on `dev`; **not yet tried on the robot**. Needs an active child (profile), a grid-calibrated robot (`CALIBRATE_GRID.bat`) and calibrated cards (`CALIBRATE_CARDS.bat`).

## How a child plays

1. Main menu -> **Games** -> **Adventure 1** or **Adventure 2** -> a mission. Missions show the child's best stars (`*`); locked ones say "(locked)". Remote B goes back one level.
2. Adventure 2 opens once **every Adventure 1 mission has a star** for this child, and its missions open in order (the engine's rule in `Progression.h`).
3. The face shows the mission and its goal. Put ELXIE on **square 14 facing up** (START pad below it) and place the pieces (cake 2, star 5, rock 10, target 11).
4. Feed action cards, up to **5**: Forward, Turn left, Turn right, Spin, Beep, Happy (Wait and Flash lights work too; Back is refused on the grid). **OOPS** removes the last card, **CLEAR** removes all, **STOP does nothing**.
5. **GO** card, head tap or remote A: ELXIE runs the cards. Forward = one grid square (29.5 cm), Left / Right = quarter turn (gyro), Spin = full turn.
6. ELXIE shows what happened. A win shows its stars; the attempt goes on so the child can try for the second star and the bonus (the cards are kept, fix them with Oops). Put ELXIE back on 14 before each GO.
7. The attempt ends when the **bonus** is reached, or when the child **leaves with remote B**: the stars earned so far are **saved first**, then ELXIE celebrates ("Well done!" with the child's total for the mission, "2 of 3 stars", as in Adventure 1) and goes back to the menu. Leaving without a win saves nothing.

Stopping a run: head tap or remote B. Safety stops: remote A + B held, lifted / tilted while driving, the front edge sensors. A Forward that would leave the mat is not driven ("Oops! off the mat").

## Missions

Each objective is worth **one star**, saved per child, in any order. The bonus ends the attempt; the second star does not.

| Mission | First star (win) | Second star | Bonus star |
|---|---|---|---|
| 2.1 Dance Party | 3+ cards run to the end | A 3-card dance with a card swapped, compared with the child's first successful 3-card dance (remembered over attempts; order alone does not count) | 5 cards |
| 2.2 Mix It Up | A dance run again with the same cards in a different order, and Oops used at least once in the attempt | Five cards in both the original and the remix | Two different dances (card sets) mixed |
| 2.3 Find the Cake | Ends on square 2 | Exactly one Happy, as the last card | Happy is the first and the last card |
| 2.4 Guess Where! | ELXIE shows its program, the child predicts the end square, the program runs and the child answers "was your guess right?" (pat, remote A or the GO card fed again within 15 s = yes; no answer or B = no) | One right guess | Right for 2 different secret programs |
| 2.5 Catch the Star | Ends on square 5 with at least one turn | Ends facing up | A second route over different squares in the same attempt |
| 2.6 Dodge the Rock (checkride) | Ends on square 11, never entered square 10 | Beep, Happy or Spin as the fifth card, after reaching 11 | On a later try, a different celebration from the one that earned the second star (remembered over attempts) |

2.4 programs (listed on the screen before GO; in turn from a first one that varies per attempt; all stay on the mat): Forward, Right, Forward (ends on 11); Forward, Forward, Left, Forward (5); Left, Forward, Right, Forward, Forward (5). Cards are refused in 2.4 ("just use GO").

A run counts only if every step finished: stopped by the child, a safety stop, a failed grid step (no line, line too wide) or off the mat = "try again".

## How it fits the engine

- The mission only judges: card events come in as `Observation::card` (`CardEvent`), and the robot side keeps its program in step with the mission's replies (`CARD_ADDED` / `CARD_REMOVED` / `CARDS_CLEARED`).
- After GO the robot reports a `CardRun` (steps, how many finished, squares crossed, off the mat, which secret program).
- Stars are per child, through `ProgressPort::commit` (the profile store or `SimProfiles`), with the sync receipt like Adventure 1. Success is shown only after the commit. A child switch cancels unfinished play; a result being saved still settles for the child who earned it.

## Decisions (to review)

- Missions are chosen in the robot menu, not with challenge cards (codes 16-31 stay free).
- Code 1 is printed **GO** (was START) and runs the cards in Card Coding too. STOP does nothing in missions (decision of 2026-12-21); in Card Coding it still clears (legacy).
- 2.2 "reordered" = same cards (same multiset), different order, compared with any dance run earlier in the attempt.
- 2.4: no answer in 15 s counts as "no"; both answers count as playing (win), only right guesses count for the second star and the bonus.
- Ending an attempt: at the bonus, or by leaving with a win (like 1.3's second park).

## Robot test checklist (supervised, on the mat)

1. A child profile is active; Adventure 1 shows its stars; Adventure 2 says "(locked)" until 1.1-1.4 each have a star.
2. Grid and cards calibrated (`grid?`, `cards?`).
3. 2.1: Spin, Beep, Happy, GO -> "Great dance!" `*`; B -> "Saving...", "Well done!" "1 of 3 stars", back to the list with `*`. Again: Spin, Beep, Beep -> `**`, still playing; five cards -> `***`, saved at once.
4. 2.3: Forward x3, GO -> stops centred on 2 -> `*`; add Happy -> `**`; Happy, Forward x3, Happy -> `***`. Forward x4 -> stops on 2, "off the mat".
5. 2.5: Forward, Forward, Left, Forward -> 5 `*`; Left, Forward, Right, Forward, Forward -> `***`.
6. 2.6: Right, Forward, Left, Forward -> 11 `*`; add Beep -> `**`; Happy instead of Beep -> `***`; Forward first -> "Bump! Rock!".
7. 2.4: the screen lists all the steps of the plan (one has five) before each GO; GO, pat within 15 s -> `**`; GO, then take the GO card out and feed it again as the answer -> `***`, and no new run starts.
8. 2.2: Beep, Spin, Happy, GO; Oops a card, re-order, GO -> `*`.
9. STOP card in a mission: nothing happens. Head tap during a run stops it; lift it while driving -> "Put me down".
10. Insert the other child's profile card during a mission -> "Mission ended"; their list shows their own stars.
11. Power off and on: stars are kept per child.
