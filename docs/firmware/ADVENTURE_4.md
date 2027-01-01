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
- It refuses to drive when it sees no clear tape ("I can't see": no tape, a table nearly as dark as the tape, or ELXIE on a black pad: start on the road, not on a pad), a strongly patterned table ("Hard to see!") or no turn ("I can't turn"). Nothing is scored.
- All the safety stops of a run apply. Without a gyro the check is skipped and the saved calibration is used.
- It ends with the tape under the middle sensors, at most 25° from the start, so ELXIE starts straight. The wheels go off early by what the turn before rolled on (2 to 20°). Serial: `turns:` with the heading after each turn.
- The gyro's zero is measured only while ELXIE stands still (400 ms, readings at most 1.5°/s apart; `GYRO_*`, `src/blocks/gyro_zero.h`), and again at every stop in Adventure 4. Not known yet: "Hold still" instead of the check, twice at most.
- Needs matte black tape on a light, plain table, indoors. Robot test 29 Dec 2026: a good run on a light wooden table; other surfaces still to test.

## The learning lap (4.5 and 4.6)

The first pat drives one lap at Slow and measures the circle ("Learning..."), then ELXIE asks, for example "Medium curve?": a pat says yes, the joystick left/right changes it (the small circle counts as 15 cm, the medium one as 29 cm). Without wheel encoders the size is only a guess from the lap time. Yes to an easy one: "Too easy! try a smaller circle". It is no run for the mission: no stars, no lap. The three speeds are then set for this circle until the mission ends; joystick up or down before a run learns another circle.

| Curve | Radius | Slow | Medium | Fast |
|---|---|---|---|---|
| Tight | below 20 cm | 12 %, stays | 20 %, leaves | 55 %, leaves |
| Medium (the 29 cm circle) | 20 to 40 cm | 12 %, stays | 20 %, stays | 55 %, leaves |
| Easy | from 40 cm | 12 %, stays | 20 %, stays | 35 %, stays |

- Measured from the start line back to it, else for one turn of the gyro from 1 s after the start. Radius = speed x time. The speed comes from the start line (time over the tape, corrected for a slant up to 30°), else from `gridcal speed`, else a guess that can be far off: use a start line.
- Put down just past the line: the lap ends at the line too, once ELXIE has turned 300°. While ELXIE is over the line, a lap (also in the mission) waits up to 60° more for it.
- "Leaves" is made to happen: ELXIE rolls in at Slow for 2.2 s (a run counts from 2 s), speeds up, and gets only 30 % of the steering the curve needs (`ROAD_LEAVE_*`).
- After those 2.2 s, 0.1 s without tape = "Too fast!" (`ROAD_LEAVE_LOST_MS`): other tape or a dark floor is not taken for the road.
- Smallest circle: 10 cm radius. Without a gyro there is no learning lap and the circle is taken as medium.
- On an easy circle nothing would leave the road, so 4.5 and 4.6 could not be won: ELXIE asks for a smaller circle, and the next pat learns that one (decision 31 Dec 2026). On a tight one only Slow stays: the 4.6 bonus is then a Slow lap after both Medium and Fast left.
- Values `ROAD_CURVE_*`, `ROAD_SPEED_*`. Robot, 31 Dec 2026: the learning lap called the 29 cm circle medium, and 4.6 worked; the values themselves are not measured.

## How a child plays

1. Main menu -> **Games** -> **Adventure 4** -> a mission. It opens once every mission up to 3.5 has a star; its missions open in order.
2. "Pat to go" (or "Put me on the road" when the line sensors see no line). Place ELXIE on the road, then **head tap** or **remote A** starts the surface check and then the run. 4.5 and 4.6: first pick the speed with the **joystick left/right** (`< Slow >`, `< Medium >`, `< Fast >`; the speed cards come later).
3. ELXIE follows the line (blue chase lights). A run ends when:
   - **lost**: no line for 0.3 s (it left the road, or was lifted off it): dizzy face, "I'm lost!";
   - **finish**: on the finish pad (4.3, 4.4 and 4.7: 6 or more of the 8 line sensors on black for about 5 cm, thin gaps between strips allowed, not in the first second; in the other missions black for 1 s = lost): "Finish!";
   - **remote B**: "Stopped";
   - **safety**: something within 8 cm in front ("Too close!"), A + B held, an edge detected, a connected remote drops out, or tilted while driving ("Put me down").
   Something in front is also the 4.1 roadblock and the 4.7 toll gate ("Roadblock!" / "Toll gate!"): take the hand away and pat. That starts a new run, which the mission joins to the one before.
   After 2 s ELXIE is ready again. **Nothing resumes by itself**: each run starts with a tap or A.
4. Remote **B** while ready, or right after a run, leaves the mission: the stars earned so far are saved first; with none it just exits. During a run the first B stops ELXIE and the next one leaves. At the question in step 5, B is "no"; press it again to leave.
5. When ELXIE asks "**A different spot?**" (4.1) / "**A different fix?**" (4.4): pat its head (or A) = yes, B or 8 s = no.
6. The attempt ends at the bonus (4.1-4.4) or with all three stars (4.5-4.7), or when the child leaves with a win. 4.7 (the checkride) shows "ELXIE Licence!".

## Missions

The rules follow the *Star Guide, Adventures 3 and 4* (29 Dec 2026), except the second star of 4.5 and the end of 4.5-4.7 (changed 1 Jan 2027). Everything for one star is done in one attempt, and an attempt saves stars only when it includes the first one: a second star's goal met before it is remembered and awarded with it. In 4.1-4.4 the bonus ends the attempt. In 4.5-4.7 it does not: play goes on until all three stars are won or the child leaves with B.

A finish, "left the road", or a stop for a hand counts only after **2 s of following** (not just put down and picked up). A lap (4.2, 4.5, 4.6) = from the **start line** back to it, in one run: a strip of tape across the road, about 10 cm wide. ELXIE starts about 10 cm behind it. ELXIE may cross it at a slant: it is seen when the black goes over 6 or more of the 8 line sensors, all at once or one after the other, within 4 s (`road::LineCounter`, `ROAD_LINE_*`; tested on the PC up to 40°). Black under 6 or more at once for over 0.7 s is no line (lifted). Over the strip ELXIE keeps to the road, or goes round as before. A crossing is a lap when ELXIE has turned 300° or more since the last one; missed once, the lap counts at 390°. Without a start line a lap is every full 360° of gyro heading, which is not exact on an uneven circle.

| Mission | First star | Second star | Bonus star |
|---|---|---|---|
| 4.1 Follow the Line | A run followed the line for **15 s**, and a run ended lost ("I'm lost" when lifted) | A hand stops ELXIE; hand away, pat, and that next run follows for **5 s** | Another 15 s run, and "a different spot?" answered yes |
| 4.2 Round and Round | One lap of the circle | A lap in each direction | 3 laps in one run |
| 4.3 Build a Road | ELXIE reaches the finish pad on the child's taped road | A finish on a road with 1 curve or more | A later finish that took 1.5 times as long as the first (a longer road) |
| 4.4 Road Repair | ELXIE got lost (the broken road), then reached the finish pad (fixed) | Lost twice before that finish, the second time at least 0.5 s further (2 breaks) | Another lost-then-fixed, and "a different fix?" answered yes |
| 4.5 Too Fast! | Left the big circle at one speed, then a lap at a lower speed | A speed left the circle after a lap at a lower speed (any speed, not only the first that failed) | A lap at the speed just below one that has already failed |
| 4.6 Twisty Turn | As 4.5, on the small circle (judged on its own, decision 2026-12-28) | A lap in each direction, at any speeds that work | With the first star: laps at 2 different speeds, or a Slow lap after both Medium and Fast left the circle (a tight circle, where only Slow stays) |
| 4.7 My Road Trip (checkride) | ELXIE travels from start to the finish pad on the child's own road | A hand stops ELXIE on the way (toll gate), a pat pays, and that next run reaches the pad | The road had 3 curves or more; curves before and after the toll gate add up |

Curves (4.3, 4.7): ELXIE counts a turn of 35° or more (`ROAD_CURVE_MIN_DEG`) that ends in a straight (turning slower than 8 °/s on average for 0.3 s) or in a turn the other way (20° back). ELXIE cuts the inside of an S and turns less than the tape does: with a 20 cm radius bends of 60° count, with 15 cm they need 70°; bends of 30° do not count. Advice for children: bend the road by a quarter turn. Two bends the same way with no straight between them are one curve (`road::CurveCounter`).

## Decisions (to review)

- Missions from the robot menu, as Adventures 1-3 (no challenge cards).
- Speeds are picked on the robot (joystick), not with speed cards: no card codes are assigned yet (codes 16-31 are free). Slow / Medium / Fast = 12 / 20 / 55 %, Fast 35 % on an easy curve (to tune). The other missions run at a fixed 12 % (`ROAD_TABLE_SPEED`), the same on every robot and surface: with a push of always 30 % for 0.15 s at the start and after a corner (`ROAD_KICK_*`), as starting takes more than rolling; nothing adjusts it to the surface, the battery or the robot (decision 30 Dec 2026; the table first, the mat is on hold). In the test build with the simulated child the joystick picks the speed, P, I, D, the turning point at corners (mm) or the push before a run (up / down) and changes it (left / right), until ELXIE is switched off.
- "2 different spots" (4.1) and "2 different fixes" (4.4) are asked; "a longer road" (4.3) is measured by time (1.5x).
- 4.6 does not remember 4.5's speeds (confirmed 31 Dec 2026).
- The robot has no "picked up" sensor any more (the bottom sensors moved into the card slot), so a lift is seen as the line disappearing: "I'm lost".
- All missions use `Motion::followRoad` and follow any track (4.5 and 4.6 since 31 Dec 2026, see the learning lap): each wheel's speed corrected to keep the tape under the middle sensors (`ROAD_CIRCLE_*`), by a PID (`ROAD_PID_*`), a turn on the spot towards the tape (1 s at most) when it slips off one end, `[Road]` lines on serial while driving. 4.2, 4.5 and 4.6 look for no corners; the others add bends of any angle and junctions (`src/blocks/road_follow.h`, values `ROAD_*`): the road goes on ahead (side road, crossroads) = straight on; it does not and the branch was on one side = turn there on the spot; branches on both sides (end of a T) = right (`ROAD_T_LEFT`), then left if no road is there; no branch before the line ends (gap, dead end) = lost. Looking for a tape that slipped off one end stops after 100°, so ELXIE does not find the road it came on; in 4.4 it looks only if the tape went off the very end of the bar, and 45° at most, as the road is meant to be broken (`ROAD_SEARCH_DEG`, `ROAD_BREAK_*`). At a square corner ELXIE turns at least 72° before it takes the road, sooner when it comes fast (`ROAD_COAST_*`), and looks back after 108° so that it does not find the road it came on (`ROAD_SQUARE_*`, `ROAD_CORNER_*`). Robot test 29 Dec 2026 (4.1 on the grid mat, some lines covered): right turns of 87-90 degrees and crossings are good. Still to test on the robot: left turns, the finish pad, a gap in the road.
- Circles (4.2, 4.5, 4.6): the steady steering a circle needs is learned on the way (`ROAD_TURN_*`, 5 % per second, 14 % at most), so the tape is under the middle. Heading not changed by 2° in 0.4 s (1 s when steering gently) = stuck, but not in the first 1.5 s (`ROAD_STALL_WAIT_MS`), when ELXIE still sets off nearly straight: a push of 30 %, then 6 % more each time, up to 48 % (`ROAD_STALL_*`). Values from the simulator, still to confirm on the robot.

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
6. 4.5: the learning lap says "Medium curve" on the 29 cm circle (serial: `circle learned`, radius near 290 mm). Slow lap, Medium lap, Fast leaves the circle -> "Good climb!", Medium lap -> `***`. 4.6 on a circle of 20 to 40 cm: Fast leaves, Medium lap, turn ELXIE around, Medium lap, Slow lap -> `***`.
7. Safety: a hand 5 cm in front while following -> "Too close!", stays stopped; A+B -> stops; B -> "Stopped".
8. Note for tuning: does it follow smoothly at each speed? Does a 2 cm tape line read reliably? Does the pad stop it? Are curves counted (serial `[RoadRunner] curve n`)?
