# Adventure 3 "ELXIE Can See!" (missions 3.1-3.5)

Game design: [Game Guide](../ELXIE%20Game%20Guide%20From%20Unboxing%20to%20Level%2022.md) section 5. Engine: [MISSION_ENGINE.md](MISSION_ENGINE.md). App message: [contracts/product/MISSION_RULES.md](../../contracts/product/MISSION_RULES.md).

| Part | Where |
|---|---|
| The missions in the engine (pure C++) | `firmware/robot/src/games/missions/adventure3/`: `Mission31Peekaboo`, `Mission32Freeze`, `Mission3xRules` (3.3-3.5), `SightTracker`, `Adventure3Config.h`, `Adventure3` (factory/storage), registered in `MissionRunner` |
| Robot side: ELXIE drives and acts by itself | `firmware/robot/src/blocks/bat_ears.*` (Blocks mode, like Card Magic); values in `blocks_config.h` (`BAT_*`) |
| Menu | `firmware/robot/src/core/LocalMenu.cpp` (Games -> Adventure 1 / 2 / 3) |
| App rule (optional) | `mission.setRule` in `contracts/product/messages.json` (the firmware has the 0.4.0 form; contract 0.6.0 extends it), `ProductProtocol.cpp`, `RobotApi::setMissionRule` -> `blocks::setSenseRule` |
| Tests | `bash firmware/robot/test_host/missions/run.sh` (`test_adventure3.cpp`, the rules) and `bash firmware/robot/test_host/cards/run.sh` (`test_bat_ears.cpp`, the robot side with the real engine, end to end) |

Status (checked against the code 2026-12-30, branch `adv_4_caliberation`): implemented and host-tested, with the one-star-per-objective scoring and the version 5 profile store; played on the robot with the remote (reported 2026-12-30; the checklist results below are not recorded). Reviewed against the software team's *Adventure 3 requirements report* (23 Dec): the app side (mission state, rule revisions, robot-to-app events, the 2.6 program in 3.3) was agreed on 2026-12-30 as contract 0.6.0 and is not built yet, except the 2.6 program in 3.3, which is still open; see The app today and Open items. Needs an active child (profile) and the front ultrasonic sensor. No mat, no cards.

## How a child plays

1. Main menu -> **Games** -> **Adventure 3** -> a mission. Adventure 3 opens once **every Adventure 2 mission has a star** for this child; its missions open in order.
2. The face shows the mission and its goal. Remote **B** leaves (the stars earned so far are saved first); in a running rule (3.3-3.5) B goes back to the rule picker.
3. **3.1 Peekaboo!** ELXIE rolls forward slowly. Put a hand (or a book...) in front: ELXIE stops and looks surprised. Take it away: ELXIE rolls on after a moment.
4. **3.2 Freeze!** First the Echo Discovery screens (Bat Ears send a sound and listen for the echo). Then ELXIE moves a little forward and back (green lights). Hold a hand in front: red light, ELXIE freezes (red lights). Hand away: green again. 6 red lights = one game.
5. **3.3-3.5 Rules.** The picker shows `< STOP >` / `IF thing - A: send`. Joystick left/right or a head tap = next command. Remote **A** sends the rule. The app may send it instead (STOP, BEEP, FACE, SPIN only; 3.3 takes only STOP from the app), see The app today.
   - 3.3 (STOP, BACK, HAPPY, BEEP, FACE, SPIN): ELXIE rolls forward and does the command when something is in front. STOP: it stops until the thing goes. BACK: it rolls back for 1 s and waits until the thing goes. HAPPY / BEEP / FACE: it does its show and **rolls on**, so the safety stop at 8 cm stops it. SPIN: it turns around and rolls away. Only STOP wins stars; the others say "Just for fun!".
   - 3.4 (the same and GO): ELXIE shows a scene, the child picks the command that fits, sends it and acts the scene out in front of ELXIE. ELXIE does the command (it stands still for 1.2 s to show STOP, HAPPY, BEEP or FACE), then says "Solved!" or "Not quite!" (the same scene again). For "Clear road" nothing may be in front: ELXIE does the command after 3 s of rolling; something in front makes it wait and start the 3 s again.
   - 3.5 (STOP, BEEP, FACE, SPIN): put a toy **behind** ELXIE. ELXIE stands still and guards (blue pulse, a clock). When someone comes near the front: STOP = "STOP!" with red lights and an alarm, BEEP = alarm and police lights, FACE = an angry face, SPIN = a full turn.
   - A command counts only once ELXIE has finished it: a spin or a roll back held by the cliff guard, or cut short by a safety stop, does not count.
6. When ELXIE asks "**2 different things?**" / "**A different thing?**" / "**Another idea?**" (3.4): pat its head (or A) = yes, B or 8 s without a pat = no. The robot cannot tell a hand from a book, so it asks.
7. The attempt ends at the bonus, or when the child leaves with a win: "Saving...", "Well done! 3 of 3 stars" (the child's total for the mission), back to the list.

Safety: ELXIE stops at **8 cm** whatever the rule says and **waits for a tap or A** ("Too close!"; interrupted motion never resumes by itself); it stops and waits ("Anybody there?", tap or A to go on) after 8 s of rolling without seeing anything; lifted or tilted while driving -> "Put me down"; remote A + B held -> "Stopped". The cliff guard stays on. Speed is 18 %.

## Missions

"Seen" = the front sensor reads **20 cm or less** (decision 2026-12-23); "gone" = more than 30 cm, or no echo, for 0.3 s. Each objective is worth **one star**, saved per child: the win (evidence bit 1), the second star (bit 2) and the bonus (bit 4). The rules follow the *Star Guide, Adventures 3 and 4* (29 Dec 2026). Everything for one star is done in one attempt, and an attempt saves stars only when it includes the win: a second star's goal met before the win is remembered ("star 2 after star 1") and awarded with it. The bonus ends the attempt.

| Mission | First star | Second star | Bonus star |
|---|---|---|---|
| 3.1 Peekaboo! | ELXIE stopped for something 3 times: it was rolling, the thing was first seen at 8 cm or farther, the wheels stopped within 0.5 s | One of those held for 3 s, then taken away (on the 1st or 2nd: from the 3rd on ELXIE asks at once) | "2 different things?" answered yes (asked at the 3rd stop and at every later one) |
| 3.2 Freeze! | A game with 5 of 6 rounds correct. A round = a red light held 0.5 s or more; correct = ELXIE was moving, saw the hand at 8 cm or farther, froze within 0.5 s and stayed frozen until the hand went | A won game with at least one correct round while ELXIE rolled backward | Two games won in a row (a lost game breaks the run) |
| 3.3 Teach ELXIE to Stop | The rule IF thing THEN STOP triggers once | STOP is sent again and triggers in a second run | "A different thing?" answered yes (asked from the 2nd STOP on) |
| 3.4 Silly Rules | 3 different scenes solved, retries allowed | "Another idea?" answered yes, and the scene solved with its other good command | 3 scenes in a row, each right on the first try (the extra round for another idea neither counts nor breaks the row) |
| 3.5 Treasure Guard (checkride) | The rule triggers 3 times in one guard (a guard ends when the child goes back to the picker, a new rule comes from the app, or a safety stop) | 3 triggers in each of 2 guards with different commands | A guard with 3 triggers lasted 1 minute |

Scenes of 3.4 (a different order each attempt, then round again): A monster! = BACK or SPIN; Rock ahead = STOP or BACK; A friend! = HAPPY or BEEP; Sleepy cat = STOP or BEEP; Clear road = GO.

Something first seen too close came in too late to stop for, and never counts as a success:

- ELXIE rolling **forward**, first seen at 8 cm or closer (3.1-3.4): the safety stop comes first ("Too close!", tap or A to go on). The sighting is dropped: no peekaboo, **no round in 3.2** (neither correct nor missed), and in 3.3 / 3.4 the rule does not fire.
- ELXIE rolling **backward** in 3.2, first seen closer than 8 cm: ELXIE freezes, and the round counts as missed when the hand goes ("Too close!", "show me from further").

With no progress for 20 s (3.3-3.5: no rule sent yet) ELXIE gives one hint.

## How it fits the engine

- **Missions still never drive.** Here ELXIE's own behaviour (`bat_ears`) drives, and the mission judges what the wheels and the front sensor did: `Observation::selfDriving` says ELXIE's behaviour is running, the wheel values are then its own (motion output scaled to -255..255), `distanceCm` is the median-filtered ultrasonic reading (-1 = no echo).
- `SightTracker` follows one sighting: seen (was ELXIE driving?), stopped (how soon), moved again, gone (how long it stayed).
- Rule missions get `Observation::sense` (`SenseEvent`: RULE_SET, RULE_FIRED, ANSWER, LEAVE) with a `RuleAction` (1 STOP, 2 BEEP, 3 FACE, 4 SPIN as in `mission.setRule`; 5 BACK, 6 HAPPY, 7 GO on the robot only). Replies are the `SENSE_*`, `FREEZE_*`, `RULE_*` and (3.4) `SCENE_*` feedback kinds.
- Bat Ears runs its own `MissionRunner` with the same ports as `MissionHost` (`blocks::setMissionPorts`); a save left pending finishes in `batears::service()`; profile switches wait for it (`blocks::missionSavePending`). `MissionHost` (GAME mode) now refuses anything but Adventure 1.
- Evidence bits: BASE = `OBJECTIVE_COMPLETION`, the second star (LONG / BACKWARD / OTHER) = `OBJECTIVE_ANOTHER`, and the bonus (DIFFERENT / TWICE / BONUS) = `OBJECTIVE_BONUS`. `MissionStore` accepts Adventures 1 to 4 and merges the objectives per child.

## The app today

What the robot does with `mission.setRule` now. Only 3.3-3.5 use the app; 3.1 and 3.2 need nothing from it.

| Mission | Commands taken from the app | What the app alone cannot do |
|---|---|---|
| 3.3 | STOP | the just-for-fun commands |
| 3.4 | STOP, BEEP, FACE, SPIN | "Clear road" (needs GO); the answers BACK and HAPPY. The other four scenes each have a good answer the app can send, but only "Sleepy cat" has two (needed for the second star) |
| 3.5 | STOP, BEEP, FACE, SPIN | nothing: every command of the mission |

- The condition is always "something within 20 cm in front". There is no distance choice, no touch condition and no choice of face.
- The child opens the mission on the robot first. A rule is taken in the picker, while a rule runs, and while ELXIE waits for a tap ("Too close!", "Stopped", ...). It is refused with `INVALID_STATE` during the invitation, a 3.4 result, a question ("Another idea?") and saving, and when no rule mission is open.
- An accepted rule **starts at once**: it replaces the running one and, in 3.3 and 3.4, ELXIE rolls as soon as nothing is in front. It also ends a safety wait without a tap. There is no separate Run, and no control session is needed.
- `ok` means the robot took the rule, **not** that the mission accepted it: in 3.4, the same answer again for "another idea" replies `ok` and then shows "Same idea!" on the robot.
- The robot tells the app only that its activity is `blocks`: not which mission is open, the scene, a trigger, a question or the guard clock. Stars arrive through progress sync after saving.
- The questions (pat, A or B) are answered on the robot only.

## Decisions (to review)

- Missions from the robot menu, as Adventures 1 and 2 (no challenge cards; the Game Guide's "insert the challenge card" is not used).
- The rule is built on the robot (OLED picker). With contract 0.6.0 (agreed 2026-12-30, not built yet) the child may also play in the app, and open the mission from either side; without the app the remote plays. While the app plays, the remote does not build rules. The guide's opening of 3.3 (the child's Dodge the Rock program shown as blocks) needs the app and is not here.
- The app's Blocks editor closing (CLOSE) does not end an Adventure 3 mission (as for Card Magic).
- "Different objects" (3.1, 3.3) is asked, not measured.
- Freeze!: ELXIE shuffles forward and back (1.2 s each way) so it stays in place; the guide only says "ELXIE moves".
- BEEP and FACE rules let ELXIE roll on; the fixed 8 cm safety stop prevents a crash and shows the difference from STOP.
- Treasure Guard: STOP in guard mode = ELXIE shouts "STOP!" (it is already still).

## Open items (from the software team's report, 23 Dec)

- The app cannot send BACK, HAPPY or GO, nor see the 3.4 scene: added in contract 0.6.0, to build.
- `mission.rule` is not advertised in `device.hello` yet (`RobotApi::missionRules`): an app with contract 0.3.0 refuses a hello with a capability it does not know. Contract 0.6.0: advertise it only to apps that say protocol 1.2.
- A rule from the app ends a safety wait and makes ELXIE roll without a tap (see The app today). Contract 0.6.0 refuses a rule while ELXIE waits; to fix with it.
- The app messages are agreed (2026-12-30, contract 0.6.0, [MISSION_RULES.md](../../contracts/product/MISSION_RULES.md)): the app or the robot opens the mission, the app joins, and the robot reports the whole state. **To build in the firmware**; until then The app today above describes the robot.
- 3.3 opening: save the child's winning 2.6 card program per profile (survives reboot), let the app read it as ordered blocks and replay it once with grid semantics. Decide first vs latest win, and what to do for children who won 2.6 before this existed.
- ELXIE drives through the Blocks motion service (cliff guard, its own 8 cm stop, lift/tilt, A+B), as Card Magic does, not through the core motion gate.
- 3.1 and 3.2 roll on after the thing in front has gone (that is the game); the report's "fresh start" per trial would need a tap each time instead. To decide after the robot test.
- The report's hardware note: the physical robot's calibration log shows grid speed 0.0 mm/s (not calibrated). Check `grid?` on the robot before the 2.6 / 3.3 replay work.

## Robot test checklist (supervised, on the floor, about 1.5 m clear in front)

To test without winning 1.1-2.6 first, flash `tools\factory\FLASH_HOME_FIRMWARE_UNLOCKED.bat` (PlatformIO build `esp32s3_unlocked`, `-DELXIE_DEV_UNLOCK_ALL`): every mission shows as open and can start; no stars are written, the child's real stars are still saved when a mission is won. Development builds only (a release build refuses the flag). Flash `FLASH_HOME_FIRMWARE.bat` again for the normal locks. Item 1 below needs the normal build.

1. A child profile is active; Adventure 3 says "(locked)" until 2.1-2.6 each have a star (with `SimProfiles`, finish Adventure 2 first).
2. 3.1: ELXIE rolls after ~1 s. Hand in front at ~15 cm -> it stops, surprised face; hand away -> rolls on, "Peekaboo! 1/3". Hold one of the first two for 3 s -> "Long peekaboo!". Three times -> "2 different things?"; pat -> 3 stars saved. A hand pushed in at 5 cm -> "Too close!".
3. 3.1: nothing in front for 8 s -> "Anybody there?"; A -> rolls again. Hold A+B -> "Stopped". Lift it while rolling -> "Put me down".
4. 3.2: Echo Discovery screens, then green lights and a forward/back shuffle that stays in place. Hand in front -> "Freeze!", red; away -> green. Freeze it once while it rolls back. 6 rounds -> "Game: 6/6", "2 of 3 stars!"; a second winning game -> 3 stars.
5. 3.3: STOP, A -> "Rule sent!", ELXIE rolls; hand -> stops, first star; B, STOP, A, a book -> "A different thing?" -> pat -> 3 stars. Try BACK: it rolls back for about 1 s.
6. 3.4: a scene ("A monster!"), pick BACK, A, hand in front -> "Solved!", "Another idea?" -> pat, SPIN -> "Good idea!"; two more scenes right on the first try -> 3 stars. A wrong command -> "Not quite!", the same scene. "Clear road": GO, keep the way empty for 3 s.
7. 3.5: toy behind ELXIE; STOP, A: "Guard 0:00" counting; walk up 3 times -> "caught 3/3"; B before 1:00, BEEP, 3 more -> "2 of 3 stars!"; keep guarding to 1:00 -> 3 stars.
8. Insert the other child's profile card during a mission -> "Mission ended". Power off and on: stars are kept per child.
9. Measure: does 18 % roll reliably on your floor? Does the sensor see a hand at 15-20 cm, and a book? Note the values for tuning (`BAT_*` in `blocks_config.h`, distances in `Adventure3Config.h`).
