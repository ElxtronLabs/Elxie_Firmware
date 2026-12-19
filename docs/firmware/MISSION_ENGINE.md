# Mission engine and the profile/storage ports

Status: **internal proposal, 2026-12-19, for review by the profile/storage developer.** Not a product contract (no app-facing change). Follows `GAME_MODES_AND_PROFILES.md` ("First shared test interface") and `ARCHITECTURE.md` §5, §7.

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

## Not in this step

Robot-side adapter (gate output and gyro to observations, feedback to face/LED/buzzer), the remote driving path during missions, the Games menu entry, the build-flagged volatile store, missions 1.2–1.4 and Adventure 2. Production wiring of the other missions waits until Mission 1.1 works offline against the real store (`GAME_MODES_AND_PROFILES.md`, delivery order).

## Tests

`bash firmware/robot/test_host/missions/run.sh` (sanitizers). Fakes: two in-memory children and a store that can delay, lose a reply, fail, or conflict. Covers the happy path, short and weak input, hints, the spin bonus, cancel, switching child during play and during saving, a generation change, commit trouble, begin rules, unlocks and totals.
