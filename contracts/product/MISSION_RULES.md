# Missions 3.3-3.5 from the app (contract 0.6.0)

> Status: agreed 2026-12-30. In the firmware except `mission.start` (answers `UNKNOWN_COMMAND`), host-tested, not yet tried on the robot. The app plays the mission except `mission.start`.

*Teach ELXIE to Stop* (3.3), *Silly Rules* (3.4) and *Treasure Guard* (3.5) can be played with the app or with the remote. **The robot runs the game either way**: rules, triggers, stars and saving are the same, and the app is a second set of buttons and a second screen. The game itself: `docs/firmware/ADVENTURE_3.md`. Fields and errors: [messages.json](messages.json).

## Who plays

1. The mission opens on the robot (Games menu) or from the app (`mission.start`). Both take the same path: the same locks, the same active child.
2. Opened on the robot:
   - no app that plays these missions has said hello (see Compatibility): the robot shows "App not connected" and the remote plays (`player: remote`);
   - otherwise the robot sends `mission.stateChanged` with `phase: inviting`, `player: none`, and waits **10 s** for `mission.join`. Without it, or when remote A is pressed, the remote plays.
3. Opened with `mission.start`: the app has joined already (`player: app`).
4. The app opens the mission's rule page, shows its instructions and then the rule builder. ELXIE stands still (`phase: picking`) until a rule is sent.

The app joins only when it shows the page and the active child belongs to the signed-in account. In the Blocks editor it asks first ("Mission started, open it?") and joins on yes.

While the app plays, the remote cannot build rules. Remote B (leave / change the rule), A + B held (stop), the head pat and A to go on or answer always work. A held for 1 s in the picker gives the mission to the remote.

## Messages

| Message | Use |
|---|---|
| `mission.stateChanged` (event) | The whole state, after every change. `seq` goes up by one (and wraps). Not sent for the running guard clock |
| `mission.getState` (query) | The same state, `mission: null` when no rule mission is open. After every hello |
| `mission.start` (cmd) | Opens a mission for `profileId`, which must be the robot's active child (`INVALID_PROFILE`). Only when the robot is idle (`BUSY`). `ADVENTURE_LOCKED`: earlier missions have no star. Never makes ELXIE move |
| `mission.join` (cmd) | The app plays this attempt. Taken in `inviting`, and in `picking` / `waiting` to come back after a lost connection. Repeating it is fine |
| `mission.setRule` (cmd) | IF `objectInFront` (within 20 cm) THEN `then`. Only in `picking`, and only while the app plays |
| `mission.input` (cmd) | The child's other buttons, see below. Only while the app plays |

`attemptId` names one attempt. A command with another one gets `INVALID_STATE`. `INVALID_STATE` also means "not in this phase": read the state again, do not repeat the command blindly.

`ok` means the robot took the command. What the mission made of it comes in the next state (`note`).

### State

| Field | Meaning |
|---|---|
| `player` | `none` while inviting, then `app` or `remote` |
| `phase` | see below |
| `rule` | the rule sent last, null before the first one |
| `scene`, `anotherIdea` | 3.4: the scene to act out, and whether it is played again for another idea. Otherwise null / false |
| `count` / `goal` | 3.3: STOP triggers / 1. 3.4: different scenes solved / 3. 3.5: catches in this guard / 3. `count` can pass `goal` |
| `stars` | stars in this attempt; in `done` the child's saved total for the mission |
| `guardMs` | 3.5 while running: how long this guard has lasted when the state was sent. The app counts on by itself; 60000 is the bonus |
| `wait` | why ELXIE waits, only in `waiting` |
| `note` | what just happened, in this one state only |

| `phase` | What happens | The app may send |
|---|---|---|
| `inviting` | the title, then waiting for the app | `join`, input `leave` |
| `picking` | ELXIE stands still for a rule | `setRule`, input `leave` |
| `running` | the rule runs. **ELXIE may move** | input `changeRule`, `leave` |
| `waiting` | stopped, see `wait`; never goes on by itself | input `goOn`, `changeRule`, `leave` |
| `result` | 3.4: solved or not, about 2 s | input `leave` |
| `asking` | 3.3 "A different thing?", 3.4 "Another idea?"; no answer in 8 s = no | input `yes`, `no`, `leave` |
| `saving` | the stars are being saved | - |
| `done` | saved: celebrate `stars` | - |
| `ended` | over without a new result (left, another child's card, not saved) | - |

`leave` keeps the stars earned so far. A pat or a remote button may answer first: the app follows the state.

| `note` | Meaning |
|---|---|
| `ruleAccepted` / `ruleRefused` | the mission took the rule / did not (3.4: the same idea again) |
| `worked` / `justForFun` | the rule triggered and counted / 3.3: any command but STOP |
| `blocked` | a spin or roll back was held or cut short: no count |
| `sceneSolved` / `sceneWrong` | 3.4 result |
| `keepClear` | 3.4 "Clear road": something is in the way |
| `starLater` / `starEarned` | the second star's goal is met before the first star / `stars` went up |
| `saveFailed` | with `ended`: the stars could not be saved |

When a star and a result come together, `note` is the star (`starEarned` or `starLater`). `count`, `stars` and `phase` are always complete.

### Commands per mission

As in the robot's picker: 3.3 `stop back happy beep face spin`; 3.4 the same and `go`; 3.5 `stop beep face spin`. Others get `note: ruleRefused`.

## Safety

- Commands from the app never skip a safety stop: `setRule` is refused in `waiting`; the child presses "go on" (`goOn`) or changes the rule first.
- The 8 cm stop, the cliff guard, lift / tilt and A + B work as with the remote.
- App lost while it plays: ELXIE stops. In `running` it goes to `waiting` with `wait: appLost`; in every phase `player` becomes `remote` and the stars earned so far stay. Nothing goes on until a pat or A.
- No control session: the mission runs on the robot.

## Compatibility

- An app that plays these missions says protocol `1.2` in `device.hello`. The robot lists `mission.rule` **only for minor 2 or higher**: apps on contract 0.3.0 refuse a hello with a capability they do not know.
- An app with a lower minor counts as not connected: the remote plays at once. An app that does not join changes nothing: after 10 s the remote plays.
- 0.6.0 makes `attemptId` required in `mission.setRule`. No released app sends the 0.4.0 form.
- Stars reach the app's progress through sync, as for every mission.
