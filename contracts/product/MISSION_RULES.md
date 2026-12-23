# Adventure 3 rules from the app (contract 0.4.0) — PROPOSAL

> Status: proposed by firmware on `feat/adventure-3`, **not agreed with the app team**. Their Adventure 3 requirements report (23 Dec 2026) asks for agreed shapes first, with a rule revision bound to the mission attempt, separate Send and Run, and robot-to-app trigger/result events. Treat this as a starting point for that discussion.

Missions 3.3–3.5 of the Game Guide (*Teach ELXIE to Stop*, *Silly Rules*, *Treasure Guard*) have the child build one rule:
**IF** something is in front **THEN** stop / beep / show a face / spin.

The robot has its own rule picker on the OLED (joystick + remote A), so the app is optional. When the app has a rule editor it sends the rule with one command.

## `mission.setRule` (cmd, app → robot)

```json
{"v":1,"type":"cmd","id":"r1","name":"mission.setRule","data":{"if":"objectInFront","then":"beep"}}
```

| Field  | Values                                 | Meaning                                                        |
| ------ | -------------------------------------- | -------------------------------------------------------------- |
| `if`   | `objectInFront`                        | the front distance sensor sees something within 20 cm           |
| `then` | `stop`, `beep`, `face`, `spin`         | what ELXIE does when the condition becomes true                |

Reply: `{"ok":true,"data":{}}` when the robot took the rule. `INVALID_STATE` when no rule mission (3.3–3.5) is open on the robot, when mission 3.3 gets anything but `stop` (its first rule is STOP), or when the robot is busy for that tick (send again). Frames with other values are `INVALID_MESSAGE`.

- Capability `mission.rule` is to be listed in the `device.hello` reply by firmware that plays Adventure 3. Not advertised yet: apps on contract 0.3.0 refuse a hello with an unknown capability. The command itself already works.
- No control session is needed: the mission runs on the robot. The child opens it from the robot's menu (Games → Adventure 3).
- The rule replaces the current one and restarts it, exactly as if the child had picked it on the robot. The mission engine judges it (`RULE_OK` / `RULE_REFUSED` on the robot's screen).
- Results and stars reach the app through progress sync as for every mission.
