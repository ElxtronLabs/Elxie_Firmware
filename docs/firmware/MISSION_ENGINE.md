# Mission engine and the profile/storage ports

Status: **internal proposal, 2026-12-19, accepted by the profile/storage developer.** Not a product contract (no app-facing change). Follows `GAME_MODES_AND_PROFILES.md` ("First shared test interface") and `ARCHITECTURE.md` §5, §7.

The mission engine (`firmware/robot/src/games/missions/`) is portable C++17 with no Arduino, transport, filesystem or motor access. It reaches profiles and storage only through two interfaces in `Ports.h`, so it can be built and tested before the durable store exists, and the same traces run against both.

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

## Mission 1.1 rules (starting values, none validated)

| Item | Rule |
|---|---|
| An action | Accepted wheel output held 300 ms at or above 77 (30 % of 255): forward, backward, left, right |
| Stop | Wheels at rest (≤ 5) for 300 ms after the child has moved |
| ★ | All five actions observed |
| ★★ | Not defined (second-star criteria are an open item); never awarded |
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
| ★★ | Not defined (open item); never awarded |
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
| ★★ | Not defined (open item); never awarded |
| ★★★ | A second clean park after driving out |
| Commit timing | After the first park the child has 15 s to start driving out, then 45 s to park again; if either runs out the attempt commits ★. Cancelling before then commits nothing |
| Help | 20 s without progress: nudge to drive in; 40 s: example (never the answer). Stopped nearer than 7 cm for 1.5 s: "back up a little", once per stop |
| Collision stop | The mission asks (`StepResult.obstacleStopCm/ClearCm`) for forward to be blocked at 6 cm (clear 9 cm) instead of Free Ride's 15/20, with no automatic back-off, only while RUNNING. The motion gate still removes forward driving. **Unmeasured safety margin: confirm braking distance on the robot before relying on it** |

Open for hardware: sensor offset from the front bumper, whether `suddenMotion` (threshold 200000000 on raw accel magnitude change) fires on a gentle wall touch and not on normal driving, braking distance at Free Ride speed, and the garage size the zone must fit.

## Robot side (written; 1.1 and 1.2 verified on the robot by the firmware developer, 1.3 not yet)

- `games/MissionHost`: shows ELXIE's reactions (face, LEDs, buzzer) for what the runner asks for; decides nothing about stars or motion.
- `RobotController` (mode `GAME`): builds the observation each loop (wheel output from the motion gate, gyro yaw rate from `MotorController::yawRate`, touch), applies the runner's stop and drive permission, lets the remote drive only while the mission allows it (same gate, lease and collision stop as Free Ride), stops on head touch, cancels on leaving, and keeps resolving a result that was already submitted.
- Games menu: "1.1 Zoom Zoom", "1.2 Go & Stop" and "1.3 Park in Garage" start the mission when profile and storage ports exist; otherwise it still says "Coming soon". Leave with a double press of B.
- `SimProfiles`: one simulated child, RAM only, for development. Built only with `-DELXIE_SIM_PROFILES=1` (development environment in `platformio.ini`); a production environment must not define it. Without it, `MissionHost` gets no ports and missions are unavailable. Replace it by the real `ProfilePort`/`ProgressPort` in `main.cpp` when they exist.

Not yet: mission 1.4 and Adventure 2, the robot's own mission invitation (Games menu for now), the app-side mission messages, and any physical tuning of the thresholds.

## Tests

`bash firmware/robot/test_host/missions/run.sh` (sanitizers). Fakes: two in-memory children and a store that can delay, lose a reply, fail, or conflict. Covers the happy path, short and weak input, hints, the spin bonus, cancel, switching child during play and during saving, a generation change, commit trouble, begin rules, unlocks and totals.
