# Card-game movement calibration plan

Status: procedure ready; physical measurements and acceptance are **pending**. Created 2026-12-21. Task: `card-game-calibration-plan`. Contract reference: `0.3.0`; this plan changes no protocol or firmware behavior.

## 1. Purpose and deliverables

Determine repeatable settings for one-cell Forward/Back movement, left/right quarter-turns and Spin on the selected mat. Keep the measured settings and their operating limits so Adventure 2 developers can reuse them without guessing distances from elapsed time.

Complete the following in order:

1. Record the robot, mat, software and measurement setup.
2. Measure individual forward/reverse moves and turns through the existing Blocks VM.
3. Tune and validate candidate settings, then validate complete routes at representative battery levels.
4. Repeat on the final robot using physical cards when it arrives.
5. Hand the measured results and remaining evidence limitations to the game-mode implementation task.

The available simulated-profile build can perform steps 1–3 without a card reader. Results from another robot are provisional until repeated on the final chassis. No physical tests have been performed by creating this document.

References: [selected cards](../product/Elxie_Code_Cards.pdf), [dimensioned mat](../product/Elxie_Mat_30cm_Grid.jpeg), [reader/control guide](CODE_CARDS.md), [mission implementation sequence](MISSION_ENGINE.md#adventure-2-card-design-and-integration-status).

## 2. Fixed targets and coordinate convention

| Item | Definition |
|---|---|
| Grid | 4 rows × 4 columns; adjacent tape centrelines 300 mm apart in both axes |
| Grid span | 1200 × 1200 mm between opposite outer boundary tape centrelines; backing-sheet size may differ |
| Numbering | Top to bottom: `1 2 3 4`, `5 6 7 8`, `9 10 11 12`, `13 14 15 16` |
| Coordinate origin | Top-left outer boundary tape centreline intersection; x right, y down |
| Cell centres | x and y each take values 150, 450, 750, 1050 mm |
| Reference point | Midpoint of the drive-wheel axle, projected onto the mat |
| Standard game start | Cell 14, reference point (450, 1050) mm, facing cell 10 |
| Forward / Back | Reference-point displacement 300 mm forward / reverse, preserving heading |
| Left / Right | Physical heading change 90 degrees anticlockwise / clockwise, viewed from above |
| Spin | One complete 360-degree clockwise turn |

These are intended physical targets. Existing Forward/Back cards still command 50% for 1 second and have not been calibrated to 300 mm. Robot length does not subtract from the required displacement.

The user reports body length approximately 300 mm. Measure body width, front/rear overhang from the axle, and protrusions. A centred rectangular body of length L and width W sweeps diameter `sqrt(L*L + W*W)` during an in-place turn; an offset axle can require more clearance. Do not assume a 300 mm-long robot stays inside a 300 mm cell while turning. Keep logical axle-cell coordinates separate from physical obstacle clearance.

## 3. Equipment and run record

Use the actual mat, a flat floor, tape measure/ruler in millimetres, a square or angle reference, removable marks, and preferably a fixed overhead camera. Arrange a clear floor area around the mat; initial unknown travel and turn sweep may extend outside the printed grid. Use the intended wheels and normal game payload. Flatten and secure the mat without changing its playing surface.

Record this before each measurement batch; use `unknown` rather than inventing missing information:

| Field | Recorded value |
|---|---|
| Date/operator and batch ID | Pending |
| Physical robot identifier; provisional or final chassis | Pending |
| Body length/width; axle-to-front/rear distances; protrusions, mm | Pending |
| Wheel/tire condition and payload | Pending |
| Mat identifier/material; actual horizontal/vertical pitch and tape width | Pending |
| Firmware commit, branch and uncommitted diff description | Pending |
| Build environment and any extra build flags | Pending |
| App/editor revision and exact test-program version | Pending |
| Battery voltage/percentage if available; charged/normal/lower-normal condition | Pending |
| Floor support, lighting, power/USB/tether arrangement | Pending |
| IMU available and sign check; motor/ramp/brake settings | Pending |
| Measurement resolution and visible chassis-marker offset from axle midpoint | Pending |

For the currently flashed software, the environment is `esp32s3_sim_profiles` on `integration/companion-mission-behavior`, based on commit `c97c2aaf1ee226d6090bd6302d7a95a423752a16` plus the uncommitted mission behavior integration. Recheck this record on the test day. Simulated mission progress is RAM-only and resets on reboot; physical motion is real.

## 4. Prepare the robot and measurement frame

1. Measure several grid intervals in both axes and confirm 300 mm tape-centre pitch and 1200 mm outer span. A photograph/PDF print scaled onto A4 is not a full-size test mat. Mark the cell centres without adding sensor-visible marks to the robot's travel path.
2. Mark a visible chassis point with a measured offset from the axle midpoint. Use that same offset for every starting and ending measurement. Do not use the nose as if it were the axle centre.
3. Place the robot stationary during power-on and gyro initialization. Confirm that Blocks can run explicitly started programs and the IMU is available. If serial access is used, `yawtest` at 115200 baud checks whether a manual left turn has positive yaw; follow its prompts while idle. It is a sign check, not an automatic 90-degree movement calibration.
4. If direction, IMU sign or availability is wrong, stop this procedure and fix that issue first. The degree-turn service has a timed fallback when the IMU is missing; do not accept that fallback as gyro-calibrated turning.
5. Identify and verify an existing stop control for the current program mode before normal runs. Do not depend on the printed STOP card: it is excluded from the design and currently only clears an idle sequence. Keep existing safety checks enabled; do not assume cliff detection is available on a chassis whose sensors were moved into the card slot.
6. Keep cables clear and slack so they do not drag the robot or bias turns. Record their arrangement and repeat final tests in the intended untethered arrangement. Reset by hand only after movement has stopped.

Gate A: geometry, reference point, program execution, directions, gyro and stop control are verified. Otherwise record the blocker and do not tune distance to compensate for it.

## 5. Use the same movement service as the cards

Create the programs in the existing Blocks editor and explicitly Run each trial. Do not measure by manually holding the Free Ride joystick: it uses a different command/control path. Do not introduce direct motor commands that bypass the existing VM and motion gate.

For each action below, add a 0.3-second wait before the next action, matching the pause emitted by the card compiler. End every test with Stop moving. Preserve the normal brake mode and ramp settings throughout a batch.

| Test | Blocks program after the normal program-start event |
|---|---|
| F(t) | Move forward at 50% for t seconds → Wait 0.3 seconds → Stop moving |
| B(t) | Move backward at 50% for t seconds → Wait 0.3 seconds → Stop moving |
| L90 | Turn left 90 degrees → Wait 0.3 seconds → Stop moving |
| R90 | Turn right 90 degrees → Wait 0.3 seconds → Stop moving |
| R360 | Turn right 360 degrees → Wait 0.3 seconds → Stop moving |

Use the degree-turn block for R360, not the separate timed Spin block. The physical Spin card compiles to a right 360-degree degree-turn command.

For multi-action tests, use separate action blocks and a 0.3-second wait after each, rather than replacing three one-cell moves with a single long drive. Their acceleration/braking behavior differs.

## 6. Forward and reverse baseline, tuning and validation

1. At the charged operating condition, start at cell 10 facing cell 6. Align the axle midpoint at (450, 750) mm. For each trial run F(1.000), let the program finish, wait until physically settled, and measure the axle endpoint. The intended next centre is cell 6. Keep the floor beyond the mat clear in case the baseline overshoots.
2. Repeat ten times from exactly the same pose. Do not reposition midway through a run. Record all outcomes, including stops, collisions and failed runs; label them invalid for distance fitting and investigate. Do not silently omit them from the batch.
3. Start at cell 10 with the same heading and repeat ten B(1.000) trials; the intended next centre is cell 14. Measure reverse separately rather than assuming equal speed in both directions.
4. For completed, uninterrupted trials, measure signed displacement along the initial heading and perpendicular drift. Define positive lateral error as right of the initial forward heading. Use displacement magnitude for the reverse timing calculation. Record settled heading error, positive for left drift.
5. Calculate mean along-axis distance, minimum/maximum, maximum absolute error from 300 mm, mean lateral drift, maximum absolute lateral drift and heading error. A mean alone is insufficient: short and long trials can cancel.
6. At the same fixed speed, estimate a candidate duration separately for Forward and Back:

   `candidate_seconds = tested_seconds * 300 / mean_distance_mm`

   Use only a positive, meaningful mean from valid trials. If wheels stall, directions are wrong or travel is erratic, resolve the cause instead of applying the formula. This ratio is only a first estimate because acceleration, braking and friction are not proportional to elapsed time.
7. Run ten trials at each candidate duration. If the proposed limits in section 9 fail, adjust one parameter at a time, assign a new batch ID and repeat. Keep the rejected batches in the record. Do not round a fractional candidate to a whole second merely to fit today's card compiler.
8. Freeze a candidate and run a fresh ten-trial validation batch per direction at the charged condition. Later repeat the same settings at normal and lower-normal battery conditions, ten trials per direction per condition. Record actual voltage/percentage when available; do not disable low-battery protection or intentionally deep-discharge the pack.

Use this row format for every move; duplicate rows as needed in the result record:

| Batch/trial | Direction | Speed % | Time s | Battery | Start pose | Along-axis mm | Lateral mm | Settled heading error ° | Completed/stopped/failed | Notes |
|---|---|---|---|---|---|---|---|---|---|---|
| Pending | — | — | — | — | — | — | — | — | — | — |

If drift grows while distance is correct, review heading-hold behavior and mechanics rather than changing time to hide drift. A different speed is a new candidate and requires fresh measurements in both directions.

## 7. Left, right and full-turn calibration

1. Use an interior cell with adequate surrounding floor clearance, such as cell 10. Mark the axle midpoint and initial physical heading using the measurement reference. Start each isolated trial at the same pose.
2. Run L90 ten times, resetting between trials. Then R90 ten times. Record physical angle, direction, axle displacement and outcome after settling. A compass/gyro reading alone is not independent evidence of the physical angle.
3. Run R360 ten times. Observe the entire rotation, using video or a continuous angle record: ending at the starting heading does not distinguish a full revolution from no revolution or two revolutions. Require one clockwise revolution.
4. If one direction systematically overshoots/undershoots, record the error and request a controlled tuning change. The existing parameters include `TURN_EARLY_STOP_DEG`, `TURN_KP`, `TURN_MIN_SPEED` and `TURN_MAX_SPEED`; change one at a time in a separate implementation task. A shared setting can affect both directions and Spin, so rerun all affected tests after any change. Fix an incorrect yaw sign before tuning gains.
5. With candidate settings frozen, repeat ten isolated trials for each of L90, R90 and R360 at each of the charged, normal and lower-normal battery conditions. Record timeout/stall/failure separately: program termination or `motion.done()` alone is not proof of a correct angle, because the service also stops on timeout.
6. Run four consecutive L90 actions and four consecutive R90 actions, with the card pauses, five times each. Measure every quarter-turn and the final heading/axle position; final orientation alone can hide intermediate errors.

| Batch/trial | Command | Battery | Requested angle ° | Observed signed rotation ° | Angle error magnitude ° | Axle drift mm | Completed/timeout/stopped/failed | Video/reference |
|---|---|---|---|---|---|---|---|---|
| Pending | — | — | — | — | — | — | — | — |

## 8. Validate complete routes

Use calibrated durations, normal 0.3-second card pauses and the same explicit Run behavior. Start with paper/flat markers rather than solid obstacles, and measure body clearance before adding physical props. Place the axle at the prescribed centre and reset heading before each run. Repeat each route five times at each battery condition; retain endpoint and intermediate observations.

| Route | Start/heading | Actions | Expected reference-point path and finish |
|---|---|---|---|
| Three-cell straight | 14 toward 10 | F, F, F | 14 → 10 → 6 → 2; 900 mm forward, original heading |
| L route | 14 toward 10 | F, R90, F | 14 → 10 → 11; finish facing right |
| One-cell square | 10 toward 6 | F, R90, F, R90, F, R90, F, R90 | 10 → 6 → 7 → 11 → 10; original position and heading |
| Star route | 14 toward 10 | F, F, L90, F | 14 → 10 → 6 → 5; finish facing left |
| Rock-detour candidate | 14 toward 10 | R90, F, L90, F, F | 14 → 15 → 11 → 7; reference point avoids cell 10; finish facing up |

The square route may exceed the proposed five-position planning strip; it is a calibration program, supported by the current 20-step runtime capacity. It does not set a mission program-length rule.

For each route record expected/actual endpoints, final heading, intermediate cell centres, maximum lateral deviation, physical body/prop clearance and whether every action completed. An endpoint on cell 7 does not prove that the path avoided the rock. A correct logical path does not establish body clearance for a robot approximately one cell long.

## 9. Proposed acceptance gates

The following are initial engineering gates, not approved product tolerances. Confirm them against measured body/obstacle clearance before accepting a release. If instruments cannot resolve these values, improve measurement or explicitly revise the gate before testing.

| Check | Initial proposed gate |
|---|---|
| Isolated Forward/Back | Each completed validation trial: along-axis error ≤10 mm, lateral error ≤10 mm, settled heading error ≤3° |
| Isolated L90/R90 | Each validation trial: angle error ≤3° and axle displacement ≤10 mm |
| R360 | One observed clockwise revolution; physical angle error ≤5° and axle displacement ≤10 mm |
| Four quarter-turns | Each individual turn meets the quarter-turn gate; final heading error ≤5° and axle displacement ≤20 mm |
| Multi-action routes | Correct intermediate logical route; endpoint within 30 mm of target centre and heading error ≤5°; no physical collision and adequate measured turn/prop clearance |
| Reliability | No unexplained timeout, stall, safety stop, runtime failure or repeated variability hidden by averages |
| Operating range | The same frozen candidate passes at every recorded battery condition on the intended chassis/mat/payload |

A stopped/failed trial is recorded and investigated, not counted as a completed success. Restart a validation batch after resolving a test-setup fault or changing settings. If a fixed timed-drive setting cannot pass across the battery range, report timed control as insufficient for that range. Do not loosen a mission's success evidence to conceal unreliable motion; consider battery-aware calibration or measured-distance feedback in a separately reviewed task.

Gate B: validated movement settings and limits are recorded for the tested robot. Gate C: those settings pass the route/clearance tests. Neither gate alone means the firmware can autonomously detect a cell or certify mission success.

## 10. Reader and physical-card confirmation on the final robot

When the reader robot arrives, record its identity and repeat geometry/gyro checks. If chassis, tires, body mass, battery or firmware motion settings differ, repeat the movement calibration rather than copying provisional constants blindly.

1. Calibrate the reader with empty slot → white end of the revised calibration card → black end → save. Keep the printed side facing the sensors when rotating the card to insert its other end. Follow [Code cards](CODE_CARDS.md#calibration-and-physical-acceptance); require a saved result and verify it after reboot.
2. Verify optical codes 1–15, one event per insertion and removal between insertions. Confirm that Owl/Turtle duplicate prints have the same codes. Calibration references must not become game steps.
3. For physical profiles, use Owl 12 / Turtle 13 only: intended mask `0x00003000`, not currently enabled by this document. Resolve first-store provisioning/backend association and disable mock-card flags before real-profile acceptance. Oops 14/Clear 15 are not profile cards.
4. Implement and test START-to-run, Oops-to-undo and Clear-to-empty, and ignore retired STOP in gameplay before accepting the revised pack's control behavior. Today START is ignored and STOP clears idle steps; new artwork does not change firmware. Until that task is complete, action-card motion can be compared using the current explicit touch/remote Run control, clearly marked as a movement test rather than START acceptance.
5. Compile/run the same one-move, turn and route sequences from real action cards and compare them against the Blocks programs. Repeat the section 9 validation gates using the final calibrated implementation and physical input path. Inspect the full Spin rotation and body clearance again.
6. Confirm shared temporary sequences do not carry another child's scored evidence. Switching profiles stops unfinished play; already-submitted results settle for the original child. Do not require per-child copies of the temporary sequence.

Gate D: the final robot passes both movement and physical-input confirmation. Keep earlier simulator results labelled provisional, not overwritten as final acceptance.

## 11. Changes to implement after measurements

This section is a handoff, not permission to modify/flash the robot automatically.

| Area | Current behavior | Implementation requirement informed by measurements |
|---|---|---|
| [Card compiler](../../firmware/robot/src/blocks/card_program.h) | `uint8_t driveSecs`, one speed/duration shared by Forward and Back | Support measured timing precision and separate forward/reverse settings if needed; do not truncate fractional seconds |
| [Card configuration](../../firmware/robot/src/blocks/blocks_config.h) | 50% / 1 s; fixed turn/ramp settings | Store only measured candidate values with units and operating limits; coordinate shared controller changes |
| [Motion service](../../firmware/robot/src/blocks/motion.cpp) | Timed straight drive with gyro heading hold; degree turns with timeout/fallback | Preserve the safety gate, braking and explicit execution; distinguish successful target attainment from timeout/guard interruption for mission evidence |
| Card controls and profile routing | Revised control behavior pending; generic profile mask may accept 14/15 if configured incorrectly | Implement the agreed commands and keep editing codes out of profile allocation |
| Mission runner/host | No Adventure 2 implementations; driving observations lack card/run evidence | Add the bounded attempt/run observations described in the mission guide, with durable result attribution |

After code changes, run the relevant card, motion, mission, storage and protocol regressions and build the affected robot environments. Preserve contract/opcode IDs; review any necessary schema change before implementation. Repeat affected physical tests after a motion-setting change. Do not globally change Free Ride behavior to compensate for card timing.

## 12. Evidence to carry into game-mode implementation

| Mission | What calibration contributes | What must still be implemented/observed |
|---|---|---|
| 2.1 Dance Party | Repeatable action execution and correct turn/Spin motion | At least three accepted action steps and an actually successful run; agreed five-step bonus; durable result |
| 2.2 Mix It Up | Comparable execution of edited sequences | Baseline run, effective Oops, reordered run and distinct-program/second-star rules scoped to this attempt |
| 2.3 Find the Cake | 300 mm move model; proposed route 14 → 10 → 6 → 2 | Actual arrival evidence, start-pose validity, and final Happy evidence for bonus |
| 2.4 Guess Where! | Known motion for stored secret programs | Explicit START, successful run, then fresh answer-phase touch; token correctness is child-reported, not sensed |
| 2.5 Catch the Star | Turn/move repeatability for target cell 5 | Observed target arrival, required turn and distinct successful alternative route |
| 2.6 Dodge the Rock | Detour/turn clearance for rock 10 and target 7 | Actual path avoids blocked area and reaches target; optional modified app program explicitly run successfully |

Before route scoring, select and verify a physical observation method: grid-crossing/line measurements, odometry or another agreed source. Inspect actual sensors and markings; numbers and artwork may trigger reflectance readings, sensor offsets matter, and sensors moved into the card slot cannot simultaneously serve navigation. Gyro heading plus elapsed time is a motion estimate, not independent position evidence. A predicted path or completed VM run must not be presented as measured arrival.

If route observation is unavailable, keep route-mission acceptance pending. 2.1/2.2 event integration and 2.4 can progress independently. Finalize scoring and bonus criteria before awarding stars; use the existing idempotent durable-save and Companion sync path.

## 13. Results and handoff template

Complete this section after testing, retain raw per-trial rows, and append changes/results to the workspace session log. No candidate value is approved while its measurement field is pending.

| Result | Value / evidence |
|---|---|
| Accepted batch IDs and raw measurement rows | Pending |
| Robot/mat/firmware/editor identities and valid battery/payload range | Pending |
| Forward speed and duration; validation min/max/errors | Pending |
| Reverse speed and duration; validation min/max/errors | Pending |
| Left/right/Spin controller settings and observed error/drift | Pending |
| Brake/ramp/heading-hold settings used | Pending |
| Worst route endpoint/heading error and minimum measured body clearance | Pending |
| Gate A setup / B moves / C routes / D final physical cards | Pending / Pending / Pending / Pending |
| Timeouts/stops/failures and their resolutions | Pending |
| Candidate persistence location/schema and precision needed | Pending design; do not invent a current settings API |
| Autonomous cell/path evidence method and validation status | Pending |
| Remaining implementation/hardware gaps and retest triggers | Pending |
| Reviewer/date and approved operating limits | Pending |

Revalidate after a chassis/wheel/motor change, changed mat material or geometry, different payload/operating battery range, or any relevant motion/brake/ramp/controller firmware change. Recheck the reader after printing stock/ink, slot geometry, sensor or threshold changes. Keep movement calibration and reader calibration as separate records.
