# Adventure 3 "ELXIE Can See!" (missions 3.1-3.5)

Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 5. Engine: [MISSION_ENGINE.md](MISSION_ENGINE.md). App message: [contracts/product/MISSION_RULES.md](../../contracts/product/MISSION_RULES.md).

| Part | Where |
|---|---|
| The missions in the engine (pure C++) | `firmware/robot/src/games/missions/adventure3/`: `Mission31Peekaboo`, `Mission32Freeze`, `Mission3xRules` (3.3-3.5), `SightTracker`, `Adventure3Config.h`, `Adventure3` (factory/storage), registered in `MissionRunner` |
| Robot side: ELXIE drives and acts by itself | `firmware/robot/src/blocks/bat_ears.*` (Blocks mode, like Card Magic); values in `blocks_config.h` (`BAT_*`) |
| Menu | `firmware/robot/src/core/LocalMenu.cpp` (Games -> Adventure 1 / 2 / 3) |
| App rule (optional) | `mission.setRule` in `contracts/product/messages.json` (contract 0.4.0), `ProductProtocol.cpp`, `RobotApi::setMissionRule` -> `blocks::setSenseRule` |
| Tests | `bash firmware/robot/test_host/missions/run.sh` (`test_adventure3.cpp`, the rules) and `bash firmware/robot/test_host/cards/run.sh` (`test_bat_ears.cpp`, the robot side with the real engine, end to end) |

Status (2026-12-23): implemented and host-tested, merged into `adv3_firm_merged` with the one-star-per-objective scoring and the version 5 profile store; **not yet tried on the robot**. Reviewed against the software team's *Adventure 3 requirements report* (23 Dec): the app side (mission state, rule revisions, robot-to-app events, the 2.6 program in 3.3) is still to be agreed, see Open items. Needs an active child (profile) and the front ultrasonic sensor. No mat, no cards.

## How a child plays

1. Main menu -> **Games** -> **Adventure 3** -> a mission. Adventure 3 opens once **every Adventure 2 mission has a star** for this child; its missions open in order.
2. The face shows the mission and its goal. Remote **B** leaves (the stars earned so far are saved first); in a running rule (3.3-3.5) B goes back to the rule picker.
3. **3.1 Peekaboo!** ELXIE rolls forward slowly. Put a hand (or a book...) in front: ELXIE stops and looks surprised. Take it away: ELXIE rolls on after a moment.
4. **3.2 Freeze!** First the Echo Discovery screens (Bat Ears send a sound and listen for the echo). Then ELXIE moves a little forward and back (green lights). Hold a hand in front: red light, ELXIE freezes (red lights). Hand away: green again. 6 red lights = one game.
5. **3.3-3.5 Rules.** The picker shows `IF thing` / `THEN < STOP >`. Joystick left/right or a head tap = next action (STOP, BEEP, FACE, SPIN; 3.3 is STOP only). Remote **A** sends the rule. The app may send it instead.
   - 3.3 and 3.4: ELXIE rolls forward and does the action when something is in front. STOP: it stops until the thing goes. BEEP / FACE: it beeps or shows a surprised face and **rolls on**, so the safety stop at 8 cm stops it (compare the results!). SPIN: it turns around and rolls away. An action counts only once ELXIE has finished it: a spin held by the cliff guard or cut short by a safety stop does not count.
   - 3.5: put a toy **behind** ELXIE. ELXIE stands still and guards (blue pulse, a clock). When someone comes near the front: STOP = "STOP!" with red lights and an alarm, BEEP = alarm and police lights, FACE = an angry face, SPIN = a full turn.
6. When ELXIE asks "**2 different things?**" / "**A different thing?**": pat its head (or A) = yes, B or 8 s without a pat = no. The robot cannot tell a hand from a book, so it asks.
7. The attempt ends at the bonus, or when the child leaves with a win: "Saving...", "Well done! 2 of 3 stars" (the child's total for the mission), back to the list.

Safety: ELXIE stops at **8 cm** whatever the rule says and **waits for a tap or A** ("Too close!"; interrupted motion never resumes by itself); it stops and waits ("Anybody there?", tap or A to go on) after 8 s of rolling without seeing anything; lifted or tilted while driving -> "Put me down"; remote A + B held -> "Stopped". The cliff guard stays on. Speed is 18 %.

## Missions

"Seen" = the front sensor reads **20 cm or less** (decision 2026-12-23); "gone" = more than 30 cm, or no echo, for 0.3 s. Each objective is worth **one star**, saved per child: the win (evidence bit 1) and the bonus (bit 4). The second star, another approach (bit 2), has no rule for 3.1-3.5 yet and is never awarded, so **two stars are the most a child can have here for now**.

| Mission | Win (1 star) | Bonus (1 more star) |
|---|---|---|
| 3.1 Peekaboo! | ELXIE stopped for something 3 times: it was rolling, the thing was first seen at 8 cm or farther, the wheels stopped within 0.5 s | "2 different things?" answered yes (asked after the 3rd stop and after every later one) |
| 3.2 Freeze! | A game with 5 of 6 rounds correct. A round = a red light held 0.5 s or more; correct = ELXIE was moving, saw the hand at 8 cm or farther, froze within 0.5 s and stayed frozen until the hand went | Two games won in a row (a lost game breaks the run) |
| 3.3 Teach ELXIE to Stop | The rule IF thing THEN STOP is sent and triggers once | "A different thing?" answered yes (asked from the 2nd trigger on) |
| 3.4 Silly Rules | A rule with BEEP, FACE or SPIN triggers (STOP does not count) | All three of BEEP, FACE and SPIN have triggered |
| 3.5 Treasure Guard (checkride) | The rule triggers 3 times in one guard (a guard ends when the child goes back to the picker or a safety stop) | That guard lasted 1 minute |

Something first seen closer than 8 cm ("Too close!") came in too late to stop for: it does not count (3.1) or is a missed round (3.2).

## How it fits the engine

- **Missions still never drive.** Here ELXIE's own behaviour (`bat_ears`) drives, and the mission judges what the wheels and the front sensor did: `Observation::selfDriving` says ELXIE's behaviour is running, the wheel values are then its own (motion output scaled to -255..255), `distanceCm` is the median-filtered ultrasonic reading (-1 = no echo).
- `SightTracker` follows one sighting: seen (was ELXIE driving?), stopped (how soon), moved again, gone (how long it stayed).
- Rule missions get `Observation::sense` (`SenseEvent`: RULE_SET, RULE_FIRED, ANSWER, LEAVE) with a `RuleAction` (1 STOP, 2 BEEP, 3 FACE, 4 SPIN). Replies are the `SENSE_*`, `FREEZE_*` and `RULE_*` feedback kinds.
- Bat Ears runs its own `MissionRunner` with the same ports as `MissionHost` (`blocks::setMissionPorts`); a save left pending finishes in `batears::service()`; profile switches wait for it (`blocks::missionSavePending`). `MissionHost` (GAME mode) now refuses anything but Adventure 1.
- Evidence bits: BASE = `OBJECTIVE_COMPLETION`, and the bonus (DIFFERENT / TWICE / BONUS) = `OBJECTIVE_BONUS`. `MissionStore` accepts Adventures 1 to 3 and merges the objectives per child.

## Decisions (to review)

- Missions from the robot menu, as Adventures 1 and 2 (no challenge cards; the Game Guide's "insert the challenge card" is not used).
- The rule is built on the robot (OLED picker). `mission.setRule` (capability `mission.rule`) is a **proposal** for the app, not agreed with the software team yet; their report asks for agreed message shapes first. The app does not open the mission: the child does, on the robot. The guide's opening of 3.3 (the child's Dodge the Rock program shown as blocks) needs the app and is not here.
- The app's Blocks editor closing (CLOSE) does not end an Adventure 3 mission (as for Card Magic).
- "Different objects" (3.1, 3.3) is asked, not measured.
- Freeze!: ELXIE shuffles forward and back (1.2 s each way) so it stays in place; the guide only says "ELXIE moves".
- BEEP and FACE rules let ELXIE roll on; the fixed 8 cm safety stop prevents a crash and shows the difference from STOP.
- Treasure Guard: STOP in guard mode = ELXIE shouts "STOP!" (it is already still).

## Open items (from the software team's report, 23 Dec)

- Second star rules for 3.1-3.5.
- `mission.rule` is not advertised in `device.hello` yet (`RobotApi::missionRules`): an app with contract 0.3.0 refuses a hello with a capability it does not know. Turn it on when the app has contract 0.4.0.
- Agree the app messages for 3.3-3.5 before either side builds them: mission identity/state for the app, a rule revision bound to the attempt, separate Send and Run, robot-to-app trigger count / action outcome / guard timer / result. `mission.setRule` is to be replaced or confirmed then.
- 3.3 opening: save the child's winning 2.6 card program per profile (survives reboot), let the app read it as ordered blocks and replay it once with grid semantics. Decide first vs latest win, and what to do for children who won 2.6 before this existed.
- ELXIE drives through the Blocks motion service (cliff guard, its own 8 cm stop, lift/tilt, A+B), as Card Magic does, not through the core motion gate.
- 3.1 and 3.2 roll on after the thing in front has gone (that is the game); the report's "fresh start" per trial would need a tap each time instead. To decide after the robot test.
- The report's hardware note: the physical robot's calibration log shows grid speed 0.0 mm/s (not calibrated). Check `grid?` on the robot before the 2.6 / 3.3 replay work.

## Robot test checklist (supervised, on the floor, about 1.5 m clear in front)

To test without winning 1.1-2.6 first, flash `tools\factory\FLASH_HOME_FIRMWARE_UNLOCKED.bat` (PlatformIO build `esp32s3_unlocked`, `-DELXIE_DEV_UNLOCK_ALL`): every mission shows as open and can start; no stars are written, the child's real stars are still saved when a mission is won. Development builds only (a release build refuses the flag). Flash `FLASH_HOME_FIRMWARE.bat` again for the normal locks. Item 1 below needs the normal build.

1. A child profile is active; Adventure 3 says "(locked)" until 2.1-2.6 each have a star (with `SimProfiles`, finish Adventure 2 first).
2. 3.1: ELXIE rolls after ~1 s. Hand in front at ~15 cm -> it stops, surprised face; hand away -> rolls on, "Peekaboo! 1/3". Three times -> `*`, "2 different things?"; pat -> 2 stars saved. A hand pushed in at 5 cm -> "Too close!".
3. 3.1: nothing in front for 8 s -> "Anybody there?"; A -> rolls again. Hold A+B -> "Stopped". Lift it while rolling -> "Put me down".
4. 3.2: Echo Discovery screens, then green lights and a forward/back shuffle that stays in place. Hand in front -> "Freeze!", red; away -> green. 6 rounds -> "Game: 6/6"; a second winning game -> 2 stars.
5. 3.3: the picker shows THEN STOP; A -> "Rule sent!", ELXIE rolls; hand -> stops; trigger again -> "A different thing?" -> pat -> 2 stars.
6. 3.4: pick BEEP, A: ELXIE beeps at ~20 cm and rolls on, stops at ~8 cm ("Too close!") and stays stopped until a tap or A; B, pick FACE, A; B, pick SPIN, A: it turns around -> 2 stars.
7. 3.5: toy behind ELXIE; pick a rule, A: "Guard 0:00" counting; walk up to the front 3 times -> "caught 3/3", `*`; keep guarding to 1:00 -> 2 stars.
8. Insert the other child's profile card during a mission -> "Mission ended". Power off and on: stars are kept per child.
9. Measure: does 18 % roll reliably on your floor? Does the sensor see a hand at 15-20 cm, and a book? Note the values for tuning (`BAT_*` in `blocks_config.h`, distances in `Adventure3Config.h`).
