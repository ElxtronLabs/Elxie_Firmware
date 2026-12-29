# Mission engine and the profile/storage ports

Status: **internal proposal, 2026-12-19, accepted by the profile/storage developer.** Not a product contract (no app-facing change). Follows `GAME_MODES_AND_PROFILES.md` ("First shared test interface") and `ARCHITECTURE.md` §5, §7.

The mission engine (`firmware/robot/src/games/missions/`) is portable C++17 with no Arduino, transport, filesystem or motor access. It reaches profiles and storage only through two interfaces in `Ports.h`, so it can be built and tested before the durable store exists, and the same traces run against both.

## Profile storage integration

The robot's Adventure 1 menu starts Zoom Zoom, Go & Stop, Garage and Special Delivery for the active child. The standard build saves through `MissionStore` to the existing two-child banks in internal ESP32 flash. A completed attempt updates that child's best stars and evidence and appends a sync receipt in the same commit. If another profile card is inserted during a pending save, the robot stops and settles that save for the original child before selecting and greeting the next child. The profile simulator and cardless Bluetooth fixture are separate build environments. The fixture remains available for testing app sync with seeded data.

During a mission the controller uses the mission's obstacle stop/clear distances (Garage: 6 cm / 9 cm) and the standard 15 cm / 20 cm distances otherwise. Automatic back-off is limited to Free Ride. An obstacle stop, input lease expiry or head touch stops motion while leaving the mission open; another drive request is required for movement. Low battery continues to warn but does not itself cancel the mission. Owner loss/change, a profile switch or the Back button ends unfinished play; owner loss/change and Back also display a mission notice. A result already being committed still settles for the child who earned it. Garage's stopping margin needs a supervised hardware test, and Special Delivery needs physical calibration because it estimates distance from wheel output.

## Layout

- `games/missions/`: the engine (`MissionRunner`, `MissionTypes`, `Mission`, `Ports`, `Progression`, `MotionClassifier`) and `MissionConfig.h` with the values every mission shares.
- `games/missions/adventure<N>/`: one folder per adventure with its missions (`Mission<id><Name>`), its own `Adventure<N>Config.h` (same `mission::cfg` namespace) and `Adventure<N>.h/.cpp`, which builds a mission by id and declares the adventure's `Storage`.
- The runner keeps one storage block, sized for the largest mission of any adventure, and builds the mission of the current attempt in it (only one attempt runs at a time; no heap). To add an adventure: add its folder, add its `Storage` to the runner's `storage_` and its `create` to `MissionRunner::find`, and add its test file.

## What the engine does

- `MissionRunner::startAttempt` → `step` (every loop, with an `Observation`) → commit → `COMPLETED`, or `cancel`. One attempt at a time.
- Phases: preparing → running → evaluating → completed, or cancelled / failed.
- A mission only watches. It never drives: the remote drives through the motion gate, and the observation carries the wheel output the gate accepted, not what the stick asked for.
- Success feedback follows the commit and never precedes it. Nothing is awarded by the engine; stars exist only once `ProgressPort::commit` says so.

## What the engine needs from you

### `ProfilePort`

| Call | Meaning |
|---|---|
| `active()` | The authorized, linked active child: `valid`, `robotId`, `generation`, stable `profileId` (not a slot). `valid=false` when nobody is linked or a switch/recovery is in progress. |
| `allocateAttemptId()` | A new attempt ID, unique and **reboot-safe** (durably reserved ranges). 0 = cannot allocate. Skipped IDs are fine. |

The runner compares `active()` on every step. If robot, generation or profile changed: unfinished play is cancelled with a stop; a result already submitted still resolves **for the child who earned it** and is not announced to the new child; a new attempt waits (`BUSY`) until that resolves.

### `ProgressPort`

| Call | Meaning |
|---|---|
| `read(profileId, generation, view)` | Read-only: `revision` and `bestStars[22]` (index = mission id − 1, 0..3). False if unreadable. |
| `commit(candidate)` | Submit `{key, stars 1..3, evidence mask, expectedRevision}`. **Idempotent by `key`.** |

`commit` is called again every step while the reply is `PENDING`. Replies:

| Status | The store means | The engine does |
|---|---|---|
| `PENDING` | Not durable yet (or the outcome is uncertain) | Keeps asking with the same candidate; tells the child about a save problem once after 5 s; keeps motion stopped |
| `COMMITTED` | Durable now, applied once | Completes, celebrates |
| `ALREADY_APPLIED` | This key was applied before (a repeat, or a write whose reply was lost) | Completes, celebrates; never a second award |
| `CONFLICT` | `expectedRevision` is stale | Re-reads the revision and resubmits (max 3), then fails |
| `FAILED` | Nothing applied | Attempt ends `FAILED`, no stars, "save problem"; a retry is a new attempt |

Store rules the engine relies on: keep the **best** stars per mission (a lower replay never reduces it); merge evidence; commit best result, unlocks and the sync entry **together**; one key is applied at most once, across reboots.

`AttemptKey` = `{robotId, generation, profileId, attemptId, missionId}`, immutable once the attempt begins. Mission ids are 1..22 in play order (1.1 = 1, 1.4 = 4, 2.1 = 5, 2.6 = 10, 3.1 = 11, 4.7 = 22).

## Unlocks

`Progression.h`: adventure 1 is open; adventure N+1 opens when the checkride of adventure N (1.4, 2.6, 3.5) has at least one star in that child's `bestStars`. The engine refuses a locked mission (`LOCKED`) even if the app asks. Totals cap at 3 per mission (30 for the first ten, 66 overall).

## Stars and objectives

Every mission has three objectives worth one star each: completion (evidence bit 1), another approach (2) and bonus (4), the three marks of the sync record. An attempt reports the objectives it met; the store merges them per child and `bestStars` is the number of distinct ones. Objectives can come in any order over any number of attempts, and earning one again adds nothing.

`ProgressView::memory` keeps what later attempts are compared with (1.1 opening action, 2.1 first three-card dance, 2.6 celebration). It is written once per child and mission and stays on the robot.

Profile banks are version 5 since this change. Older banks are corrected when they are read (`profiles::upgradeObjectives`): 3 stars with known completion and bonus evidence become 2 stars, and the sync revision moves on so the app and backend take the corrected record. Records whose meaning is not known keep their stars and are listed in `Child::reviewMissions` (printed at boot). Firmware from before version 5 cannot read a version 5 bank.

## Mission 1.1 rules (starting values, none validated)

| Item | Rule |
|---|---|
| An action | Accepted wheel output held 300 ms at or above 77 (30 % of 255): forward, backward, left, right |
| Stop | Wheels at rest (≤ 5) for 300 ms after the child has moved |
| ★ | All five actions observed |
| ★★ | The first driving action differs from the one that opened the child's first successful run (remembered with that run) |
| ★★★ | The spin as well: turning on the spot, gyro integral ≥ 330° (a little under a full turn), at any time before the fifth action ends the mission |
| Help | Waits 20 s without progress, then a nudge toward an action not done yet, then at 40 s an example; never the answer; the ladder restarts with progress |

Values live in `MissionConfig.h`. The yaw sign convention is positive = turning left.

## Mission 1.2 Go & Stop rules (starting values, none validated)

A round is one GO (green light, "GO!") then one STOP (red light, "STOP!"). All of it is judged on the wheel output the gate accepted.

| Item | Rule |
|---|---|
| Clean round, GO | Driving sustained 300 ms at output 77 or more, started within 1.5 s of GO (already rolling counts as reacting at once) |
| Clean round, STOP | Wheels at rest (output ≤ 5) within 1.2 s of STOP and still until STOP ends. A slow creep is not stopped |
| Missed round | Told apart (did not drive on GO / did not stop on STOP), shown kindly, counts for nothing and is played again. No game over |
| ★ | 5 clean rounds |
| ★★ | Drove backward for 300 ms on GO in one of the clean rounds |
| ★★★ | 3 clean rounds in a row, at any point |
| Help | After every second miss in a row ELXIE nudges about what went wrong ("green means drive" / "red means stop") |
| Timing | GO lasts 3–5 s, STOP 2.5–4 s, 1.5 s of "get ready" before each round; lengths come from a generator seeded by the attempt, so a test repeats exactly |

## Mission 1.3 Park in the Garage rules (starting values, none validated)

Judged on the front distance sensor ("Bat Ears", `Observation.distanceCm`, ≤ 0 = no echo), the wheel output the gate accepted, and the IMU bump (`Observation.bump`, from `SensorSnapshot.suddenMotion`).

| Item | Rule |
|---|---|
| Clean park | Child drove forward 300 ms (a stop already next to a wall does not count); then wheels at rest 600 ms with the wall reading 7–14 cm on every reading, finished by a fresh reading (a missing echo up to 400 ms is tolerated, never counts as evidence); no bump since the robot was last out of the garage |
| Out of the garage | Wall reads ≥ 25 cm for 400 ms. Clears a bump and the "drove in" flag, so the next park needs a new drive in |
| Bump | IMU sudden motion while driving forward for ≥ 300 ms (start-up jolts ignored) and the wall ≤ 20 cm or no echo. Spoils the current park until the robot backs out; kind message, no game over. Ignored after the first park |
| ★ | One clean park |
| ★★ | A clean park reached with 3 separate forward pushes on that approach. A push starts 10–30 cm from the wall, after at least 150 ms at rest, and lasts at least 100 ms (`PARK_CREEP_*`, `PARK_PUSH_*`) |
| ★★★ | A second clean park after driving out |
| Commit timing | After the first park the child has 15 s to start driving out, then 45 s to park again; if either runs out the attempt commits what the first park earned. Cancelling before then commits nothing |
| Help | 20 s without progress: nudge to drive in; 40 s: example (never the answer). Stopped nearer than 7 cm for 1.5 s: "back up a little", once per stop |
| Collision stop | The integrated controller applies the mission's 6 cm stop and 9 cm clear distance while running, without automatic back-off. The stopping margin remains unverified on hardware. |

Open for hardware: sensor offset from the front bumper, whether `suddenMotion` (threshold 200000000 on raw accel magnitude change) fires on a gentle wall touch and not on normal driving, braking distance at Free Ride speed, and the garage size the zone must fit.

## Mission 1.4 Special Delivery rules (starting values, none validated)

The Adventure 1 checkride: a light cup on ELXIE's back; drive the set distance and stop. Judged only on the wheel output the gate accepted (no new observation fields). **There is no odometry on the robot** (the encoder pins are defined but unread), so distance is dead-reckoned and is a travel estimate, not a measurement; the cup is not sensed.

| Item | Rule |
|---|---|
| Travel estimate | Net average wheel output integrated over time (reversing takes distance back; turning on the spot adds none; a gap in the loop counts at most 100 ms), scaled by an **assumed** 300 mm/s at output 255 (`DELIVERY_FULL_SPEED_MM_S`, to be calibrated on the robot) |
| A delivery | One drive from rest to rest (rest confirmed after 300 ms). Under 10 cm = a tap, ignored silently |
| In the window | 60 cm ± 20 cm: delivered. Shorter / longer: told apart, kindly, counts for nothing, played again. No game over |
| ★ | A delivery in the window |
| ★★ | At 20 cm, once per delivery, the Happy lights play. Coming to rest within 2 s is a cue stop: the travel estimate is kept and the star is earned when the child drives on and delivers. A cue stop already in the window and not left for 4 s is judged as the delivery, without this star (`DELIVERY_CUE_*`) |
| ★★★ | That delivery also ended with a gentle stop |
| Gentle stop | Cruise = peak output in the last 1 s before rest; time from the last sample at 80 % of cruise to the first sample at rest gives the rate; gentle if it is at most 400 output units/s (150 → 0 takes about 300 ms or more). Judged on accepted output, as neither the gate nor the motor driver ramps. The IMU bump is not used |
| Help | 20 s without progress: nudge; 40 s: example (never the answer); a drive or a verdict restarts the ladder |
| Unlock | One star on 1.4 opens Adventure 2 (`Progression.h`) |

Open for hardware: the real speed at each output (calibration), whether a delivery window of 40–80 cm suits the room, and whether the 400 output/s limit really keeps the cup on the robot.

## Robot side (written; 1.1 and 1.2 verified on the robot by the firmware developer, 1.3 and 1.4 not yet)

- `games/MissionHost`: shows ELXIE's reactions (face, LEDs, buzzer) for what the runner asks for; decides nothing about stars or motion.
- `RobotController` (mode `GAME`): builds the observation each loop (wheel output from the motion gate, gyro yaw rate from `MotorController::yawRate`, touch), applies the runner's stop and drive permission, lets the remote drive only while the mission allows it (same gate, lease and collision stop as Free Ride), stops on head touch, cancels on leaving, and keeps resolving a result that was already submitted.
- Games menu: "1.1 Zoom Zoom", "1.2 Go & Stop" and "1.3 Park in Garage" and "1.4 Special Delivery" start the mission when profile and storage ports exist; otherwise it still says "Coming soon". Leave with a double press of B.
- `SimProfiles`: one simulated child, RAM only, for development. Built only with `-DELXIE_SIM_PROFILES=1` (development environment in `platformio.ini`); a production environment must not define it. Without it, `MissionHost` gets no ports and missions are unavailable. Replace it by the real `ProfilePort`/`ProgressPort` in `main.cpp` when they exist.

Not yet: the robot's own mission invitation (Games menu for now), the app-side mission messages, and any physical tuning of the thresholds.

## Adventure 2 (Card Magic): implemented 2026-12-22, not yet tried on the robot

- `games/missions/adventure2/`: `Adventure2Rules` (the six missions' rules), `Mission2xCardMagic` (one `Mission` for 2.1-2.6) and `Adventure2` (factory/storage). Registered in `MissionRunner`; tests in `test_host/missions/test_adventure2.cpp`.
- A card mission watches cards and runs, not the wheels: `Observation::card` (`CardEvent`: ADD, OOPS, CLEAR, RUN_DONE with a `CardRun`, ANSWER, LEAVE). Other missions always see `NONE`. Replies are `CARD_*` feedback kinds (added / refused / removed / cleared, secret program, result message, ask, stars so far).
- An attempt ends at the bonus, or when the child leaves with a win (LEAVE: the stars earned so far are committed first). The second star never ends an attempt. Leaving with no win cancels: nothing is stored.
- Robot side: `blocks/card_magic` (Blocks mode: card reader, grid steps from `feat/grid-step`, gyro turns, lift/tilt and A+B safety stops) runs its own `MissionRunner` with the same ports as `MissionHost` (`blocks::setMissionPorts` in `main.cpp`). A save left pending finishes in `cardmagic::service()`; profile switches wait for it.
- Games menu: Games -> Adventure 1 / Adventure 2 -> missions, with the active child's stars and locks from `Progression.h` (Adventure 2 opens after all of Adventure 1, then in order).
- Controls: GO (code 1) runs, Oops (14) removes the last card, Clear (15) removes all, STOP (2) does nothing in missions. Rules, scoring choices and the robot checklist: [ADVENTURE_2.md](ADVENTURE_2.md).

## Adventure 3 (ELXIE Can See!): implemented 2026-12-23, not yet tried on the robot

- `games/missions/adventure3/`: `Mission31Peekaboo`, `Mission32Freeze`, `Mission3xRules` (one `Mission` for 3.3-3.5), `SightTracker`, `Adventure3Config.h` and `Adventure3` (factory/storage). Registered in `MissionRunner`; tests in `test_host/missions/test_adventure3.cpp`.
- ELXIE drives by itself here, but missions still only judge: `Observation::selfDriving` (ELXIE's own behaviour runs; the wheel values are its own) with the wheels and `distanceCm`, and `Observation::sense` (`SenseEvent`: RULE_SET, RULE_FIRED, ANSWER, LEAVE; `RuleAction` 1 STOP .. 4 SPIN). Other missions always see `selfDriving = false` and `NONE`. Replies are the `SENSE_*`, `FREEZE_*` and `RULE_*` feedback kinds.
- Endings as Adventure 2: at the bonus, or leaving with a win; leaving with nothing cancels. The second star is not defined and never awarded.
- Robot side: `blocks/bat_ears` (Blocks mode: slow roll, Freeze! shuffle, rule picker, guard; 8 cm safety stop, lift/tilt and A+B stops) runs its own `MissionRunner` with the same ports; host test `test_host/cards/test_bat_ears.cpp` runs it against the real engine. App rule: `mission.setRule` (contract 0.4.0). `MissionHost` (GAME mode) plays only Adventure 1.
- Games menu: Games -> Adventure 1 / 2 / 3 (Adventure 3 opens after all of Adventure 2). Details and the robot checklist: [ADVENTURE_3.md](ADVENTURE_3.md).

## Adventure 4 (Road Builders): implemented 2026-12-28 on `feat/adventure-4`, not yet tried on the robot

- `games/missions/adventure4/`: `Mission4xRoad` (one `Mission` for 4.1-4.7), `Adventure4Config.h`, `Adventure4` (factory/storage). Registered in `MissionRunner`; tests in `test_host/missions/test_adventure4.cpp`.
- ELXIE follows the road by itself; missions judge the runs: `Observation::roadEvent` (`RoadEvent`: START with the speed, END with `RoadEnd` LOST / FINISH / STOPPED / SAFETY and the following time, ANSWER, LEAVE) and, while following, `Observation::road` (`RoadState`: heading change and curves). Replies are the `ROAD_*` feedback kinds. Other missions see `NONE` and `following = false`.
- Robot side: `blocks/road_runner` (Blocks mode) with its own `MissionRunner`; end-to-end host test `test_host/cards/test_road_runner.cpp`. Details: [ADVENTURE_4.md](ADVENTURE_4.md).

## Adventure 2 card design and integration status

The user-supplied [Elxie_Code_Cards.pdf](../product/Elxie_Code_Cards.pdf) provides action and calibration artwork. [Code cards](CODE_CARDS.md) records the format and missing pack items. User clarification on 2026-12-21: START executes the previously entered sequence; STOP has no defined role and is excluded. The selected revised three-sheet PDF now assigns Owl 12, Turtle 13, Oops 14 and Clear 15. Oops/Clear handlers remain pending. START does not select a mission; printed STOP remains excluded.

*(Superseded 2026-12-22: missions 2.1–2.6 are now implemented, see "Adventure 2 (Card Magic)" above. The plan below is kept for its acceptance gates.)* Missions 2.1–2.6 had IDs, storage slots and progression rules but no mission implementations, runner construction/storage registration or robot menu entries. The current runtime still ignores START and uses STOP to clear idle steps; the clarified controls require code changes.

The temporary card sequence can be shared. It does not need separate per-child buffers or automatic clearing on a switch. A scored attempt is child-specific: retain its immutable `AttemptKey`, executed sequence and run identity, and collect edit/run evidence only within that attempt. Profile change cancels unfinished play and invalidates its evidence; a previously submitted result still settles for the original child. A new player may explicitly START the same sequence in a new attempt without inheriting earlier completion/edit/bonus evidence. Preserve existing isolation of persistent child programs.

Movement measurements and the hardware handoff follow the [Card-game calibration plan](CARD_GAME_CALIBRATION_PLAN.md). Finish its setup/movement/route gates before treating calibrated motion as accepted, and its final-card gate when the reader robot arrives. Calibration does not replace the physical path/arrival evidence below.

### Ordered implementation tasks and acceptance gates

1. **Confirm controls, inventory and scoring.** START runs a nonempty entered sequence; no automatic execution on card entry or mission selection. Exclude STOP without reusing code 2. Define Oops = remove last step and Clear = remove all steps; use the selected Oops 14/Clear 15 and Owl 12/Turtle 13 patterns, reserve code 2, and agree the six Adventure 2 challenge-card patterns. Keep 14/15 out of the physical profile mask; 12/13 correspond to mask 0x00003000, not yet enabled. Review the 32-code limit against the later pack before printing. Finalize each mission's completion, second-star/another-approach and bonus rules, including how long an attempt stays open for a second run. The guide's second-star distinction and 2.2's two-dance bonus overlap need an explicit rule, not invented thresholds.
2. **Implement and verify card controls.** Route START to the existing VM execution path, with an empty-program response and no restart while running. Ignore retired STOP in gameplay. Add Oops/Clear while editing and preserve existing execution safety stops. Reader debounce, repeated START, undo/clear on empty input, maximum capacity and unknown/calibration cards get host regressions. No editing control may create completion evidence.
3. **Add bounded card/VM observations.** At the smallest integration seam, report accepted sequence revision, effective edit kind, run start with immutable sequence, and terminal outcome (completed, user-cancelled, safety-stopped, load/runtime failure). Associate each observation with attempt and run identity. Choose a fixed bounded representation and handle overflow by stopping/invalidation rather than awarding unverifiable progress. Drain observations on the main loop, with one execution owner and the existing VM/motion gate. Test dropped/stale/duplicate outcomes, stopped runs and profile switches. These are proposed internal events, not an existing API.
4. **Deliver 2.1 end to end.** Add adventure2 construction/storage registration and a development menu entry, then score only a successful VM run of at least three accepted action steps; the guide proposes a five-step bonus. START, editing, profile and calibration cards do not count as steps. Test failed/stopped runs, retry, profile changes during execution/save, duplicate completion, reboot and durable storage failure. Celebration follows a durable commit; verify correct-child app sync using the existing Companion path. Validate the actual reader/VM path with printed cards when hardware is available.
5. **Add 2.2 using the same observations.** Establish a completed baseline dance in this attempt, require an effective Oops edit, and compare a successfully executed reordered sequence with that baseline. Removing from an empty program is not evidence. Define whether a reorder must preserve the same action multiset, what counts as a distinct dance and how another-approach differs from the bonus. Retained drafts do not carry previous-child edit/run evidence.
6. **Establish route evidence before 2.3/2.5/2.6.** The confirmed mat uses 300 mm tape-centre spacing, 1200 mm grid span, and cell 14 facing 10 as start; one Forward targets a 300 mm axle-midpoint displacement and turns target 90 degrees; current cards instead drive 1 s at 50% output. Inspect actual usable grid/line sensors and hardware before selecting the measurement method. Robot length is approximately one cell: verify body width, axle/sensor offsets and turn sweep; do not assume the body fits inside a cell throughout a turn. Logical cell position and physical obstacle clearance are separate requirements. Measure distance/turn repeatability and define start-pose reset, crossing detection, missed/ambiguous observations, path/target tolerance and blocked-motion outcomes. The six sensors moved into the card slot cannot also be assumed available for navigation. A simulated route or completed VM proves intended commands, not actual target arrival. If actual route evidence is unavailable, mark these missions pending rather than awarding route success.
7. **Implement the remaining missions in order.** Use the evidence matrix below. 2.4 can be developed independently while physical route measurement is being resolved. Keep all scoring on the robot. Use cake cell 2, star cell 5, rock cell 10 and target cell 11 for the guide's proposed layouts from start 14; validate actual swept-body clearance. Add mission challenge-card routing once patterns are agreed, preserving profile routing precedence and explicit START execution.
8. **Hardware and app acceptance.** Resolve first-store provisioning and real profile mask/backend association; calibrate the reader with this stock using the revised single card's white end and black end. The PDF repeats each profile design as spare copies, not additional children. Use the [dimensioned mat](../product/Elxie_Mat_30cm_Grid.jpeg) and the movement procedure in [Code cards](CODE_CARDS.md) for hardware measurements. Run two-child, offline/reboot and interrupted-save cases for each mission. For 2.6's optional bonus, implement the editable card-to-app block round-trip, prove that a modified version was explicitly executed on the robot, and add cross-repository contract review only if a protocol change is needed. Do not treat receipt/upload alone as successful execution.

### Mission evidence matrix (proposed, not implemented)

| Mission | Evidence required for completion | Additional evidence for the guide's bonus |
|---|---|---|
| 2.1 Dance Party | Successful run of at least 3 accepted action steps in this attempt | Successful 5-step dance; exact length/limit and scoring policy to finalize |
| 2.2 Mix It Up | Completed baseline, effective Oops edit, then successfully run reordered sequence | Two distinct successful dances; distinguish from second-star criteria before coding |
| 2.3 Find the Cake | Observed end at cake square from the configured start pose | Happy is the final action in the successfully completed target-reaching run |
| 2.4 Guess Where! | Mission-selected stored program explicitly run with START, then a fresh head-touch confirmation in the answer phase | Two distinct stored programs completed and separately confirmed; the robot records the child's report, not sensed token position |
| 2.5 Catch the Star | Successful route containing a turn and observed end on the star | Second distinct successful route; distinguish from another-approach scoring |
| 2.6 Dodge the Rock | Observed path never enters blocked square and ends on target | App-edited version of that program returned and explicitly executed successfully; acceptance rule for the edited route still to finalize |

Challenge selection, entering cards, pressing START, compiling, uploading and stopped/failed runs do not by themselves earn stars. Reuse the existing durable candidate/idempotency and synchronization path; do not derive authoritative progress from UI acknowledgements.

This is an ordered implementation plan. No control, mission runtime, reader-code or protocol change is made by this documentation update.

## Tests

`bash firmware/robot/test_host/missions/run.sh` (sanitizers). `test_engine.cpp` holds the engine tests, `test_adventure<N>.cpp` each adventure's missions, `test_common.h` the shared fakes. Fakes: two in-memory children and a store that can delay, lose a reply, fail, or conflict. Covers the happy path, short and weak input, hints, the spin bonus, cancel, switching child during play and during saving, a generation change, commit trouble, begin rules, unlocks and totals.
