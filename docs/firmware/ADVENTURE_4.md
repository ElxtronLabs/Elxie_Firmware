# Adventure 4 "Road Builders" (missions 4.1-4.7)

Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 6. Engine: [MISSION_ENGINE.md](MISSION_ENGINE.md).

| Part | Where |
|---|---|
| The missions in the engine (pure C++, one class for 4.1-4.7) | `firmware/robot/src/games/missions/adventure4/`: `Mission4xRoad`, `Adventure4Config.h`, `Adventure4` (factory/storage), registered in `MissionRunner` |
| Robot side: ELXIE follows the road by itself | `firmware/robot/src/blocks/road_runner.*` (Blocks mode, like Card Magic); values in `blocks_config.h` (`ROAD_*`) |
| Menu | `firmware/robot/src/core/LocalMenu.cpp` (Games -> Adventure 1 / 2 / 3 / 4) |
| Tests | `bash firmware/robot/test_host/missions/run.sh` (`test_adventure4.cpp`, the rules) and `bash firmware/robot/test_host/cards/run.sh` (`test_road_runner.cpp`, the robot side with the real engine, end to end), `bash firmware/robot/test_host/road/run.sh` (corners and junctions on simulated roads) |

Road Builders is available alongside Adventures 1–3. Each mission has three stars: completion, the second star and the bonus. The firmware saves all three objective marks per child and reports them through Companion sync. Robot calibration and physical playtesting are pending.

## The surface check

Every run starts with it, in all seven missions, so no calibration by hand is needed on a new table (`src/blocks/road_surface.*`, values `ROAD_SURFACE_*`, test `test_host/road/test_surface.cpp`). After the pat ELXIE turns about 30° left, 30° right and back over the tape ("Sniff sniff...", about 1.5 s), and each line sensor learns this table and this tape. Then the run starts.

- The result is in RAM and for this mission only. The calibration saved on the robot is the starting point (it knows how the sensors differ) and is never changed.
- Not repeated after a roadblock (4.1) or toll gate (4.7) stop: the pat goes on at once.
- It refuses to drive when it sees no clear tape ("I can't see": no tape, a table nearly as dark as the tape, or ELXIE on a black pad: start on the road, not on a pad), a strongly patterned table ("Hard to see!") or no turn ("I can't turn", or "Battery empty!" at 0 %, also when the power switch is off and ELXIE runs on USB only). Nothing is scored.
- Turns keep to about 70 °/s here (`ROAD_TURN_DPS`) and 110 °/s in the corners (`ROAD_CORNER_DPS`): the power follows the gyro, as robots differ a lot.
- The mat can hold both wheels even at full power (robot test 30 Dec 2026: both motors stalled, the battery sagged from 7.7 to 5.5 V). ELXIE then turns with one wheel at a time, left and right in turns (`src/blocks/road_turn.h`, `ROAD_WALK_*`), in the check and in the corners of that run. Not robot-tested yet. `[Sniff]` lines on serial show the power, the heading and the battery voltage.
- All the safety stops of a run apply. Without a gyro the check is skipped and the saved calibration is used.
- Needs matte black tape on a light, plain table, indoors. Robot test 29 Dec 2026: a good run on a light wooden table; other surfaces still to test.

## How a child plays

1. Main menu -> **Games** -> **Adventure 4** -> a mission. It opens once every mission up to 3.5 has a star; its missions open in order.
2. "Pat to go" (or "Put me on the road" when the line sensors see no line). Place ELXIE on the road, then **head tap** or **remote A** starts the surface check and then the run. 4.5 and 4.6: first pick the speed with the **joystick left/right** (`< Slow >`, `< Medium >`, `< Fast >`; the speed cards come later).
3. ELXIE follows the line (blue chase lights). A run ends when:
   - **lost**: no line for 0.3 s (it left the road, or was lifted off it): dizzy face, "I'm lost!";
   - **finish**: on the finish pad (4.3, 4.4 and 4.7: 6 or more of the 8 line sensors on black for about 6 cm, not in the first second; in the other missions black for 1 s = lost): "Finish!";
   - **remote B**: "Stopped";
   - **safety**: something within 8 cm in front ("Too close!"), A + B held, an edge detected, a connected remote drops out, or tilted while driving ("Put me down").
   Something in front is also the 4.1 roadblock and the 4.7 toll gate ("Roadblock!" / "Toll gate!"): take the hand away and pat. That starts a new run, which the mission joins to the one before.
   After 2 s ELXIE is ready again. **Nothing resumes by itself**: each run starts with a tap or A.
4. Remote **B** while ready leaves the mission (the stars earned so far are saved first).
5. When ELXIE asks "**A different spot?**" (4.1) / "**A different fix?**" (4.4): pat its head (or A) = yes, B or 8 s = no.
6. The attempt ends at the bonus, or when the child leaves with a win. 4.7 (the checkride) shows "ELXIE Licence!".

## Missions

The rules follow the *Star Guide, Adventures 3 and 4* (29 Dec 2026). Everything for one star is done in one attempt, and an attempt saves stars only when it includes the first one: a second star's goal met before it is remembered and awarded with it. The bonus ends the attempt.

A finish, "left the road", or a stop for a hand counts only after **2 s of following** (not just put down and picked up). A lap = the gyro heading turned **350°** while following, in one run.

| Mission | First star | Second star | Bonus star |
|---|---|---|---|
| 4.1 Follow the Line | A run followed the line for **15 s**, and a run ended lost ("I'm lost" when lifted) | A hand stops ELXIE; hand away, pat, and that next run follows for **5 s** | Another 15 s run, and "a different spot?" answered yes |
| 4.2 Round and Round | One lap of the circle | A lap in each direction | 3 laps in one run |
| 4.3 Build a Road | ELXIE reaches the finish pad on the child's taped road | A finish on a road with 1 curve or more | A later finish that took 1.5 times as long as the first (a longer road) |
| 4.4 Road Repair | ELXIE got lost (the broken road), then reached the finish pad (fixed) | Lost twice before that finish, the second time at least 0.5 s further (2 breaks) | Another lost-then-fixed, and "a different fix?" answered yes |
| 4.5 Too Fast! | Left the big circle at one speed, then a lap at a lower speed | The first speed that failed came after a lap at a lower speed | A lap at the speed just below one that has already failed |
| 4.6 Twisty Turn | As 4.5, on the small circle (judged on its own, decision 2026-12-28) | A lap in each direction, at any speeds that work | Laps at 2 different speeds (with the first star) |
| 4.7 My Road Trip (checkride) | ELXIE travels from start to the finish pad on the child's own road | A hand stops ELXIE on the way (toll gate), a pat pays, and that next run reaches the pad | The road had 3 curves or more; curves before and after the toll gate add up |

Curves (4.3, 4.7): ELXIE counts a turn of 45° or more between two straights (turning slower than 8 °/s for 0.6 s).

## Decisions (to review)

- Missions from the robot menu, as Adventures 1-3 (no challenge cards).
- Speeds are picked on the robot (joystick), not with speed cards: no card codes are assigned yet (codes 16-31 are free). Slow / Medium / Fast = 10 / 20 / 55 % (to tune). The other missions start at about 9 cm/s on every robot and surface (`ROAD_BASE_MMPS`, worked out from the robot's own `gridcal speed`; 8 % without it) and speed up to about 20 cm/s on a straight road (`ROAD_CRUISE_*`), back to the base speed for bends, corners and uneven tape. So the straight lines of the mat go fast and a tape laid by hand slowly, without knowing the surface. Motor power is corrected for the battery, by 10 % at most (`ROAD_BATTERY_MV`).
- "2 different spots" (4.1) and "2 different fixes" (4.4) are asked; "a longer road" (4.3) is measured by time (1.5x).
- 4.6 does not remember 4.5's speeds.
- The robot has no "picked up" sensor any more (the bottom sensors moved into the card slot), so a lift is seen as the line disappearing: "I'm lost".
- 4.5 and 4.6 use the Blocks engine's existing follower (`Motion::followLine`, P steering, `FOLLOW_KP`), so "too fast" still shows. The other missions use `Motion::followRoad` and follow any track: each wheel's speed corrected to keep the tape under the middle sensors (`ROAD_CIRCLE_*`), a turn on the spot towards the tape (1 s at most) when it slips off one end, `[Road]` lines on serial while driving. The surface is not known before. If ELXIE gets stuck (the raw readings stop changing for 0.8 s, as on the grid mat) it gets 5 % more power every 0.25 s until it moves, up to 15 % and then, slower, 40 % for a stiff robot. Once it moves the extra fades again, as rolling takes less than starting (`src/blocks/road_push.h`, `ROAD_PUSH_*`). The gyro damps the swing, so a tape that is not quite straight gives no zigzag (`ROAD_STEER_*`). At a square corner (the branch reaches the outer sensors all at once) it turns at least 72° before it takes the road; if the road is under the bar sooner, it rolls on to it first and then finishes the turn (`ROAD_SQUARE_*`). How far beside the road it comes out goes into where it turns at the next corner (`ROAD_LEARN*`). 4.2 looks for no corners; the others add bends of any angle and junctions (`src/blocks/road_follow.h`, values `ROAD_*`): the road goes on ahead (side road, crossroads) = straight on; it does not and the branch was on one side = turn there on the spot; branches on both sides (end of a T) = right (`ROAD_T_LEFT`), then left if no road is there; no branch before the line ends (gap, dead end) = lost. Robot test 29 Dec 2026 (4.1 on the grid mat, some lines covered): right turns of 87-90 degrees and crossings are good. Still to test on the robot: left turns, the finish pad, a gap in the road.

## What you need

- The mat's road side (a line and a big circle) or black tape (about 2 cm wide) on a light floor or chart paper; a **small circle** for 4.6; a **finish pad**: a black square about 10 × 10 cm (wider than ELXIE's sensor bar) at the end of the road.
- Line sensors calibrated once at the factory; the surface check adapts them to each table.
- Indoor light (sunlight disturbs the IR sensors).

## Robot test checklist (supervised)

1. Flash the test build (simulated child, every mission open):
   `%USERPROFILE%\.platformio\penv\Scripts\pio.exe run -d firmware\robot -e esp32s3_sim_unlocked -t upload`
2. Games -> Adventure 4 -> 4.1. Off the road: "Put me on the road"; on it: "Pat to go". Tap: ELXIE follows. After 15 s "15 s! Now lift me"; lift it: dizzy "I'm lost!" -> `*`. Again from another spot for 15 s -> "A different spot?" -> pat -> bonus. Before that, the roadblock: hand in front after 2 s or more -> "Roadblock!", hand away, pat, 5 s -> second star.
3. 4.2 on the circle: lap 1 -> `*`, B; turn ELXIE around, lap 1 -> `**`; keep going to lap 3 -> `***`.
4. 4.3 / 4.7: tape a road ending on a black pad; ELXIE stops "Finish!". 4.3 with a curve -> second star. 4.7 with 3 curves and a toll gate stop -> `***` and "ELXIE Licence!".
5. 4.4: leave a gap in the tape -> "I'm lost! now fix the road"; close the gap -> finish -> `*`. With 2 gaps, fixed one at a time from the same start -> `**`.
6. 4.5: Slow lap, Medium lap, Fast leaves the circle -> "Good climb!", Medium lap -> `***`. 4.6: Fast leaves, Medium lap, turn ELXIE around, Medium lap, Slow lap -> `***`.
7. Safety: a hand 5 cm in front while following -> "Too close!", stays stopped; A+B -> stops; B -> "Stopped".
8. Note for tuning: does it follow smoothly at each speed? Does a 2 cm tape line read reliably? Does the pad stop it? Are curves counted (serial `[RoadRunner] curve n`)?
