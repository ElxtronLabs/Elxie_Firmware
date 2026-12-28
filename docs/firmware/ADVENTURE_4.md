# Adventure 4 "Road Builders" (missions 4.1-4.7)

Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 6. Engine: [MISSION_ENGINE.md](MISSION_ENGINE.md).

| Part | Where |
|---|---|
| The missions in the engine (pure C++, one class for 4.1-4.7) | `firmware/robot/src/games/missions/adventure4/`: `Mission4xRoad`, `Adventure4Config.h`, `Adventure4` (factory/storage), registered in `MissionRunner` |
| Robot side: ELXIE follows the road by itself | `firmware/robot/src/blocks/road_runner.*` (Blocks mode, like Card Magic); values in `blocks_config.h` (`ROAD_*`) |
| Menu | `firmware/robot/src/core/LocalMenu.cpp` (Games -> Adventure 1 / 2 / 3 / 4) |
| Tests | `bash firmware/robot/test_host/missions/run.sh` (`test_adventure4.cpp`, the rules) and `bash firmware/robot/test_host/cards/run.sh` (`test_road_runner.cpp`, the robot side with the real engine, end to end) |

Status (2026-12-28): implemented and host-tested on `feat/adventure-4`, made from `dev` (decision 2026-12-28), so **without Adventure 3**: on this branch Adventure 3 shows "(soon)" and Adventure 4 opens only with the test build `esp32s3_sim_unlocked`. **Not yet tried on the robot.** Stars follow `dev` (1 = win, 3 = win + bonus).

## How a child plays

1. Main menu -> **Games** -> **Adventure 4** -> a mission. It opens once every mission up to 3.5 has a star; its missions open in order.
2. "Pat to go" (or "Put me on the road" when the line sensors see no line). Place ELXIE on the road, then **head tap** or **remote A** starts a run. 4.5 and 4.6: first pick the speed with the **joystick left/right** (`< Slow >`, `< Medium >`, `< Fast >`; the speed cards come later).
3. ELXIE follows the line (blue chase lights). A run ends when:
   - **lost**: no line for 0.3 s (it left the road, or was lifted off it): dizzy face, "I'm lost!";
   - **finish**: on the finish pad (6 or more of the 8 line sensors on black for 0.15 s, not in the first second): "Finish!";
   - **remote B**: "Stopped";
   - **safety**: something within 8 cm in front ("Too close!"), A + B held, or tilted while driving ("Put me down").
   After 2 s ELXIE is ready again. **Nothing resumes by itself**: each run starts with a tap or A.
4. Remote **B** while ready leaves the mission (the stars earned so far are saved first).
5. When ELXIE asks "**A different spot?**" (4.1) / "**A different fix?**" (4.4): pat its head (or A) = yes, B or 8 s = no.
6. The attempt ends at the bonus, or when the child leaves with a win. 4.7 (the checkride) shows "ELXIE Licence!".

## Missions

A finish, or "left the road", counts only after **2 s of following** (not just put down and picked up). A lap = the gyro heading turned **350°** while following, in one run.

| Mission | Win (1 star) | Bonus (3 stars) |
|---|---|---|
| 4.1 Follow the Line | A run followed the line for **15 s**, and a run ended lost ("I'm lost" when lifted) | Another 15 s run, and "a different spot?" answered yes |
| 4.2 Round and Round | One lap of the printed circle | 3 laps in one run |
| 4.3 Build a Road | ELXIE reaches the finish pad on the child's taped road | A later finish that took 1.5 times as long as the first (a longer road) |
| 4.4 Road Repair | ELXIE got lost (the broken road), then reached the finish pad (fixed) | Another lost-then-fixed, and "a different fix?" answered yes |
| 4.5 Too Fast! | Left the big circle at one speed, then a lap at a lower speed | A lap at the speed just below one that left the circle (the fastest that works) |
| 4.6 Twisty Turn | As 4.5, on the small circle (judged on its own, decision 2026-12-28) | Laps at 2 different speeds |
| 4.7 My Road Trip (checkride) | ELXIE travels from start to the finish pad on the child's own road | That road had 3 curves or more |

Curves (4.7): ELXIE counts a turn of 45° or more between two straights (turning slower than 12 °/s for 0.6 s).

## Decisions (to review)

- Missions from the robot menu, as Adventures 1-3 (no challenge cards).
- Speeds are picked on the robot (joystick), not with speed cards: no card codes are assigned yet (codes 16-31 are free). Slow / Medium / Fast = 22 / 35 / 55 % (to tune). Missions other than 4.5 / 4.6 run at Slow.
- "2 different spots" (4.1) and "2 different fixes" (4.4) are asked; "a longer road" (4.3) is measured by time (1.5x).
- 4.6 does not remember 4.5's speeds.
- The robot has no "picked up" sensor any more (the bottom sensors moved into the card slot), so a lift is seen as the line disappearing: "I'm lost".
- Line following is the Blocks engine's existing follower (`Motion::followLine`, P steering, `FOLLOW_KP`). It is not tuned for tight curves or speed yet.

## What you need

- The mat's road side (a line and a big circle) or black tape (about 2 cm wide) on a light floor or chart paper; a **small circle** for 4.6; a **finish pad**: a black square about 10 × 10 cm (wider than ELXIE's sensor bar) at the end of the road.
- Calibrated line sensors (they must read the tape as black and the floor as white).
- Indoor light (sunlight disturbs the IR sensors).

## Robot test checklist (supervised)

1. Flash the test build (simulated child, every mission open):
   `%USERPROFILE%\.platformio\penv\Scripts\pio.exe run -d firmware\robot -e esp32s3_sim_unlocked -t upload`
2. Games -> Adventure 4 -> 4.1. Off the road: "Put me on the road"; on it: "Pat to go". Tap: ELXIE follows. After 15 s "15 s! Now lift me"; lift it: dizzy "I'm lost!" -> `*`. Again from another spot for 15 s -> "A different spot?" -> pat -> `***`.
3. 4.2 on the circle: "Lap 1!" -> `*`; keep going to lap 3 -> `***`.
4. 4.3 / 4.7: tape a road ending on a black pad; ELXIE stops "Finish!". 4.7 with 3 curves -> `***` and "ELXIE Licence!".
5. 4.4: leave a gap in the tape -> "I'm lost! now fix the road"; close the gap -> finish -> `*`.
6. 4.5 / 4.6: Fast leaves the circle -> "Too fast!"; Slow / Medium laps -> stars.
7. Safety: a hand 5 cm in front while following -> "Too close!", stays stopped; A+B -> stops; B -> "Stopped".
8. Note for tuning: does it follow smoothly at each speed? Does a 2 cm tape line read reliably? Does the pad stop it? Are curves counted (serial `[RoadRunner] curve n`)?
