# Code cards and Card Coding

Code: `firmware/robot/src/blocks/card_reader.*`, `card_coding.*`, `card_program.*`. Settings: `blocks_config.h` (section "Code-card slot"). Printable cards: [Elxie_Code_Cards.pdf](../product/Elxie_Code_Cards.pdf).

The user selected the revised three-sheet pack `Elxie_Code_Cards-1.pdf` on 2026-12-21, superseding the earlier two-sheet pack. The repository PDF is a byte-for-byte copy of that revision, under the stable link above. It contains codes 1–15, including Owl/Turtle profiles and Oops/Clear, plus one calibration card with white and black ends. The duplicate Owl/Turtle prints on sheet 2 have the same respective codes and are spare copies, not four child identities. STOP remains in the artwork but is excluded by the user's gameplay decision. Printed labels and PDF commentary do not override the decisions and current-source status below.

## Physical design and printing

- Card size: 85.6 × 54 mm. The strip is on the left short edge: six cells at 7 mm pitch, 42 mm overall length and 11 mm depth, centred on the 54 mm edge.
- Insert the strip edge first, in the arrow direction, with the printed side facing the sensors. Top-to-bottom order is b0, b1, b2, b3, b4, P; b0 is the least significant bit.
- Print at 100% with page fitting disabled, cut on the dashed lines, and measure the strip before use. The supplied design specifies matte 250–350 gsm stock and laser or pigment-black printing; avoid glossy stock or lamination. Verify actual IR contrast with the reader rather than relying on visible colour.
- The PDF explicitly leaves strip depth/position open to adjustment after the slot and end stop are built. Confirm insertion depth and all six sensor centres on hardware before final production printing. Use the same stock and finish for calibration and play cards.

## How a card is read

Six TCRT5000 sensors in the slot read a 6-cell black/white strip on the card's short edge (7 mm per cell).

| Cell on the card (top to bottom) | b0 | b1 | b2 | b3 | b4 | P |
|---|---|---|---|---|---|---|
| Mux channel | 14 | 8 | 10 | 12 | 13 | 11 |

- White cell = 1. The card code is b0..b4 (0-31). P makes the number of white cells odd, so an empty slot (all black) and an all-white card never count, and any single misread cell is caught.
- The slot is read 50 times a second. A card counts when it reads the same valid code for 150 ms. It counts once: the slot must be empty again before the next card counts.
- A card that still reads wrong after 0.7 s gives "Try again" once. Pushing it in properly still counts.
- A cell is white when its reading is below the cell's line: 800 by default. White cells read about 150-200; black cells 1200-3700 (lighter next to a white cell); the empty slot 1650-2850. `CALIBRATE_CARDS.bat` measures the empty slot, the all-white and the all-black card and puts each line a quarter of the way from white to the lower of black / empty.

## Cards

| Code | Card | Strip b0..P | Current firmware behavior |
|---|---|---|---|
| 1 | START card coding | WBBBBB | Nothing (reserved). Card Coding opens from the menu |
| 2 | STOP card coding | BWBBBB | Clears the steps (you stay in Card Coding) |
| 3 | Forward | WWBBBW | Drive forward at 50 % for 1 s |
| 4 | Back | BBWBBB | Drive backward at 50 % for 1 s |
| 5 | Turn left | WBWBBW | Turn left 90° (gyro) |
| 6 | Turn right | BWWBBW | Turn right 90° (gyro) |
| 7 | Spin | WWWBBB | Turn right 360° |
| 8 | Wait | BBBWBB | Wait 1 s |
| 9 | Beep | WBBWBW | Beep |
| 10 | Flash lights | BWBWBW | Blink the lights white for 1 s |
| 11 | Happy | WWBWBB | Happy reaction (face, sound) |
| 12 | Profile A · Owl | BBWWBW | Reader decodes 12; normal profile linking/selection requires configured mask and provisioned storage. Simulator does not use real profile selection. |
| 13 | Profile B · Turtle | WBWWBB | Reader decodes 13; same profile readiness requirements as Owl. |
| 14 | Oops | BWWWBB | Designed: remove last entered step. Editing behavior not implemented. |
| 15 | Clear | WWWWBW | Designed: empty sequence. Editing behavior not implemented. |

The revised calibration card has `WWWWWW` (white) on its left edge and `BBBBBB` (black) on its right edge. Insert the white end for the WHITE step, then rotate the same card in its plane and insert the black end for the BLACK step, keeping the printed side facing the sensors. They are raw reflectance references, not game commands or profile cards. Both fail odd parity; the black reference is indistinguishable from an empty slot at the decoded-pattern level. Outside calibration the white reference may produce "Try again", while black reads as empty.

The selected design assigns codes 1–15; code 2 remains reserved/excluded rather than available for reassignment. Codes 0 and 16–31 remain unassigned by this pack. Profile patterns are specifically 12 and 13: the corresponding mask is `(1u << 12) | (1u << 13)` = `0x00003000`. This is the intended physical-card mask, not an enabled build setting; the source default remains zero. Do not include Oops 14 or Clear 15 in the profile mask even though the older generic registration code permits unused codes in this range. The PDF's statement that all new codes are unknown is a historical simplification: the current normal runtime has profile routing when ready, while Oops/Clear still lack editing handlers.

## Confirmed gameplay decisions (2026-12-21)

The user's clarification takes precedence over older guide wording and printed labels:

- **START / Go:** feed action or movement cards to build the sequence, then insert START to execute that sequence in the selected game. START is a control command, not a program step or a mission selector. A challenge card (or, during development, the menu) selects the mission; execution still waits for START. Reject an empty sequence without movement. An already running sequence must not restart on repeated START input.
- **STOP:** no gameplay meaning is defined. Exclude this design from the play pack and planned game controls. The current firmware's clear-all behavior is legacy behavior to remove in a later code task; it is not the agreed meaning. Keep numeric code 2 reserved until an explicit allocation decision; do not silently turn it into Clear or Oops.
- **Oops / Clear:** Oops removes the most recently entered step; Clear empties the whole sequence. Both designs are now present: Oops = 14, Clear = 15. Their editing handlers still need implementation. Existing touch/button safety stops remain separate from editing and START.
- **Shared temporary sequence:** separate per-child draft buffers are not required for card gameplay. The unsaved sequence may be reused by the next player. Pin each scored attempt and run to its child, robot generation, mission, attempt ID and immutable executed sequence. A profile change stops/cancels unfinished play; discard that attempt's edit/run evidence, and attribute any already-submitted save to its original child. Reusing the sequence must not reuse another child's Oops count, completed runs or earned evidence. Persistent saved child programs remain isolated as before.

These are confirmed product semantics and implementation requirements. The current-firmware table and walkthrough describe the older runtime until the control changes are implemented.

## Card Coding

The robot's main menu (remote: stick left / right, stick press = select) is: Games, Free Ride, Block Coding, Card Coding. Block Coding and Card Coding open only from this menu. Double-tapping the touch pad does nothing any more (holding it still pets Elxie), and action cards do nothing outside Card Coding. In the normal profile-enabled build, profile/link routing runs first, so a linked profile card can select its child outside Card Coding or interrupt it safely.

Current implementation (before the pending START/STOP update):

1. Choose **Card Coding** in the menu: the face shows "Card Coding".
2. Put in action cards one by one (take each one out before the next). The face shows each new step, for example "3 Turn left". Max 20 steps.
3. Touch the head pad, or press remote A (or the stick): the robot runs the steps, showing each one as it goes, then "Done!". Touch or press again to stop.
4. The STOP card clears the steps.
5. Remote B goes back to the menu. The steps are kept in RAM until cleared or the robot is switched off, so a child can come back and continue.

- Action cards (including START/STOP) are ignored while the steps run. Profile routing still runs first; a different linked profile can stop the activity and switch the child.
- Petting and the 2-second touch stop are off in Card Coding (one touch stops). Remote A + B held together and the lift / tilt stop still work.
- If the app opens its Blocks page, Card Coding ends.
- The steps become a normal Blocks program in RAM (not saved in a slot) and run on the Blocks VM.

## What changed for the moved sensors

- Blocks: "table edge" and "picked up" blocks never trigger; "object near" works only at the front corners (C1 ch 9, C2 ch 15).
- Games: the rear obstacle flags are always false (Inverted Drive no longer blocks backing up), and the pit flag in app telemetry is always false.

## USB serial commands (115200 baud)

| Command | What it does |
|---|---|
| `cardtest` | Live print 4 times a second: raw value and W/B of each cell, and the decoded card. Send again to stop. |
| `calcards` | Serial-monitor calibration, 5 s per step: empty slot, all-white card, all-black card. Prints and saves the lines. (`CALIBRATE_CARDS.bat` does the same with Enter between steps.) |
| `calcard empty` / `white` / `black` / `save` | The steps `CALIBRATE_CARDS.bat` sends (1 s measurement each, then save). |
| `cards?` | Prints the saved white/black lines. |
| `irstream on` / `off` | Streams all 16 IR channels 20 times a second for the IR test page (`IR v0,...,v15 cells code`). |
| `irinfo?` | Prints the IR channel map and card lines (used by the IR test page). |

Every card that goes in is also logged: `[Cards] slot reads b0..P WWBWBB -> code 11 Happy`.

## Test checklist

1. `cardtest`, empty slot: all six cells `B`, "empty".
2. Each card: the cells match the card, top to bottom; code and name are right.
3. `CALIBRATE_CARDS.bat`: CARDS_RESULT=OK, and the action cards read right in its check.
4. Home screen: a Forward card does nothing; double tap does nothing; holding the pad pets Elxie.
5. Menu: four icons; Block Coding opens the saved programs, remote B comes back.
6. Menu → Card Coding; Forward, Turn right, Beep, Happy: the face shows each step.
7. Touch: the robot runs all four steps, then "Done!". Remote A runs them again; pressing again stops.
8. Lift the robot during a Forward step: "Put me down", program stops.
9. Remote B without clearing: return to the menu and reopen Card Coding; the steps remain. Then insert STOP: "Cleared"; leaving and reopening must not restore those cleared steps.
10. Free Ride and each game still work; Blocks programs from the app still run.

## Calibration and physical acceptance

1. Use the normal Home firmware and keep the robot idle during reader calibration. The Windows factory entry point is `tools/factory/CALIBRATE_CARDS.bat`; on a serial monitor at 115200 baud, use `calcards` or the individual commands above.
2. Measure a genuinely empty slot, then the revised calibration card's white end, then its black end, fully inserted and held still. The individual commands measure for 1 s each; wait for each `CALCARDS EMPTY/WHITE/BLACK` result before proceeding, then issue `calcard save`.
3. Require a saved result: `CALCARDS OK ... (saved)`, not `(NOT SAVED)`. Each sensor needs at least 300 ADC units between white and the lower of black/empty readings. The firmware places its threshold 25% of that gap above white and stores the calibration in `/cardcal.bin`.
4. Inspect `cards?`, reboot, and confirm that the saved thresholds reload. Use `cardtest` to check codes 1–15 against the table; recognition of 12–15 is distinct from their profile/editing behavior, removing each card until the empty state settles before reinserting. Confirm one event per insertion, held-card suppression, partial-insertion rejection/recovery, and no game/profile event from calibration references.
5. Check mixed black/white action strips as well as the two uniform references; neighbouring cells and insertion depth can change readings. Repeat with the intended printing stock and normal lighting. Do not infer reader calibration success from a VM or mission host test.

## Profile cards using this format

The existing reader already decodes all 32 five-bit values with the same parity cell, so a profile card can reuse this optical format without a second reader. Use the selected Owl pattern 12 and Turtle pattern 13 for the two child cards. Compute P with `cards::codeToCells`; neither calibration reference is a usable profile pattern. A card pattern identifies a locally linked card; it is not the backend child ID. The stored association maps that pattern to the stable child identity.

The normal runtime checks profile/link handling before passing an event to Card Coding. Selecting a different linked child stops activity and settles pending saves before completing the switch. Selecting a child is retained after its card is removed, allowing the single slot to read action cards for that child. Removal is needed between action-card insertions as well; the system does not read a whole program strip simultaneously.

The current Card Coding draft is one shared RAM buffer (`g_steps` / `g_count`) and survives deactivation. This is acceptable for a shared, unsaved card sequence; per-child copies or automatic clearing are not required. The new scored-mission integration must separately pin result ownership and reset attempt-local evidence on profile changes. Keeping a draft does not authorize resuming interrupted execution.

Physical enrollment still requires a configured `ELXIE_PROFILE_CARD_MASK` (currently default 0), initialized robot profile storage, and the authorized app/backend association. `MissionStore::requestProvision()` exists but has no normal runtime caller, so the designs do not resolve first-time provisioning. Disable `ELXIE_DEV_MOCK_CARD_ID` for real-card acceptance; existing mock associations persist and must not be silently reassigned or erased.

### Development touch cards (normal `esp32s3_dev` build)

Until the reader is calibrated, `esp32s3_dev` sets `ELXIE_DEV_BUILD=1` and `ELXIE_DEV_TOUCH_CARDS=1` (`src/profiles/TouchCardInput.*`). A release environment must leave both unset. The fixture and simulated builds ignore them. Testers need no extra flag.

- **Storage:** on a robot with no profile banks, boot initializes one empty roster through `requestProvision()`. It uses a MAC-derived robot ID and a random generation. Existing banks, links and selection are never replaced.
- **Enrollment:** `profile.beginLink` with an empty slot returns `CARD_NOT_PRESENT` and opens a 30 s touch window. If both robot slots are full, it returns `PROFILE_LIMIT` before any tap. The first debounced press at the idle home screen presents the lowest unallocated code (Owl 12, then Turtle 13); a held press counts once. That virtual card stays in the slot for up to 3 min, or until `profile.link` succeeds or the app disconnects. The normal `ProfileLinkService` handles `BUSY`, `CARD_CHANGED`, `CARD_IN_USE`, `LINK_EXPIRED` and the idempotent lost-reply retry. A tap never creates or saves a child. Petting is suppressed while enrollment owns the sensor. No wire change: contract 0.3.0.
- **Switching:** with two linked children, a short tap (≤ 450 ms, under PetMode's 500 ms hold) at the idle home screen selects the other child. It uses the same path as physical card insertion: stop, settle, durable selection, then `profile.changed`. Holds, Free Ride, games, Blocks, pairing and in-progress switches are ignored. Touch-to-stop during motion is unchanged.
- **Physical reader:** a card in the slot always takes precedence over the virtual card. Physical reads still require `ELXIE_PROFILE_CARD_MASK`. Once that mask includes 12 and 13, physical cards select the saved links through the same services.

## Current game-mode limits and Adventure 2

- Pending control update: wire START to the existing execution path after sequence entry; ignore retired STOP as a gameplay command; add Oops 14 and Clear 15 editing controls, and restrict physical profile allocation to 12/13. Currently START does nothing, STOP clears idle steps, and touch/remote buttons run or stop. The current behavior is not the clarified gameplay design. The "Oops" load-error message is not an undo command.
- These action cards already compile into a normal Blocks VM image, with a 20-step limit. They run in RAM and are not currently saved as a named child program or exposed as an editable card sequence in the app.
- Adventure 2 IDs and progress slots exist, but its scored missions are not implemented. Start 2.1 with a small interface reporting accepted steps, program revisions, run/completion and cancellation/safety-stop outcomes from the existing card/VM runtime to the mission engine. Specify these as future events, not an existing API. Keep one execution owner and use the existing VM and motion safety gate.
- For 2.1, test the three-card dance and five-card bonus with successful execution and durable profile progress. For 2.2, agree how to recognise changed order and distinct dances and how Oops editing should work before implementing it. Calibration cards and profile cards must never count as program steps or mission evidence.
- For route missions 2.3–2.6, decide how target/crossing success is observed. Forward/Back currently mean 50% output for 1 s, not one mat crossing; turns request 90° and Spin 360°. Measure motion on the intended mat before scoring routes. Finishing VM execution alone does not prove arrival at a target. Card-to-app editable block round-trip for 2.6 is still work to implement and agree across firmware/UI.

See [Mission engine](MISSION_ENGINE.md) for the Adventure 2 integration sequence. Firmware changes, new card semantics and contract changes require a separate implementation task; this design registration does not enable them.

## Missing designs and physical pack inventory

The selected revision now supplies Oops 14, Clear 15, Owl 12 and Turtle 13; these are no longer missing designs. Their runtime readiness is described above.

| Item still absent from the selected PDF | Scope | Purpose/status |
|---|---|---|
| Six mission/challenge cards, 2.1–2.6 | Adventure 2 | Select mission and show start pose/setup; code allocation and mission routing pending. The robot menu can be the development selector. |
| Adventure 3 and Adventure 4 challenge cards | Later scope | The guide describes five and seven missions respectively; artwork/routing not supplied here. |
| Slow, Medium, Fast | Adventure 4 | Three speed controls; not required to begin 2.1. |
| Family challenge cards | Post-Licence free play | Content/count/reader semantics still to define. |

START supplies Go; no separate Go card is needed. Back, Wait and Flash Lights are already present. No Repeat/loop card is required by the documented Adventure 2 missions. Exclude the printed STOP from the play pack.

The physical kit also needs repeated action copies: Forward ×5, Left ×2 and Right ×2, plus Spin, Beep and Happy as described in the guide. Print duplicates of the same pattern, not new IDs. The numbered program strip and cake/star/rock/target/guess pieces are additional materials. A five-position planning strip does not change the runtime's 20-step limit.

The reader has 32 possible values. Codes 1–15 are now assigned/reserved, leaving 17 unassigned values (0 and 16–31). Retaining all nine actions, START/Oops/Clear, two profiles, 18 challenge cards and three speed cards would require 35 active values before family cards or reserved STOP. Review future contextual selection or a format extension before allocating the later pack; no encoding change is introduced here.

## Confirmed mat geometry and movement calibration target

Follow the standalone [Card-game calibration plan](CARD_GAME_CALIBRATION_PLAN.md) for the exact test programs, trial counts, record tables, acceptance gates and later game-mode handoff. The targets below summarize that plan; they are not measured calibration results.

Reference: [dimensioned grid](../product/Elxie_Mat_30cm_Grid.jpeg), supplied and selected by the user on 2026-12-21. It supersedes the guide's earlier approximate 25 cm assumption and the orientation in the earlier mat photograph.

- Four rows × four columns. Adjacent tape centrelines are 300 mm apart in both axes; the grid spans 1200 × 1200 mm from outside boundary tape centreline to opposite boundary tape centreline. This is not the white interior width or total backing-sheet size.
- Numbering, top row to bottom row: `1 2 3 4`, `5 6 7 8`, `9 10 11 12`, `13 14 15 16`. Start at cell 14 facing upward toward 10.
- One Forward targets a 300 mm displacement of the drive-wheel axle midpoint between adjacent cell centres; one Back targets 300 mm in reverse. Left/Right target 90-degree heading changes, Spin a right 360-degree turn. Robot length does not subtract from the 300 mm displacement.
- In coordinates measured right/down from the top-left boundary tape centreline, cell centres lie at 150, 450, 750 and 1050 mm. Start cell 14 is (450, 1050) mm; three Forward steps target 10 → 6 → 2, totalling 900 mm.
- The user reports robot length approximately equal to the 300 mm cell pitch. Measure body width, axle location and any protrusions before declaring clearance. A centred rectangular body L × W sweeps diameter `sqrt(L² + W²)` about its centre; with L = 300 mm and nonzero width, that exceeds a single cell. An offset axle can increase the sweep further. Grid tapes are navigational markings, not walls; crossing a marking with the body during a turn need not be a route violation. Actual rock/target layout must leave the swept body clear. Define logical cell tracking by the axle midpoint separately from physical collision checks.
- Place the axle midpoint on a cell centre for each test; do not substitute nose-to-line distance. Record its offset from a convenient visible chassis marker. The robot's nose/body and a forward-mounted line sensor reach a boundary before its axle midpoint does, so any line-based stop must account for that offset.

Calibration can use the already-flashed simulated-profile build and explicit Blocks runs, without a card reader. At fixed 50% input, measure ten 1-second Forward runs on the physical mat, including final coast/braking; adjust duration initially by `new_time = old_time * 300 / mean_distance_mm`, then remeasure because ramping makes this approximate. Calibrate reverse separately. Log duration, forward/reverse distance, sideways drift, final heading and battery condition. The card compiler currently accepts whole-second drive duration; fractional calibrated timing needs an implementation update before card use.

Measure ten left and ten right 90-degree turns using the Blocks degree-turn command, plus right 360 degrees for Spin; this exercises the card motion path rather than the timed-spin block. Verify settled angle and axle drift, followed by four quarter-turns in each direction. Test three Forward steps with the card compiler's 0.3-second pauses, an L route, and a one-cell square. An initial proposed tolerance is ±10 mm per move / ±3 degrees per quarter-turn, subject to measured obstacle/body clearance, not a validated product guarantee. Repeat at representative battery levels. No runtime calibration coefficients can be inferred from the image or body length alone.

For this numbering, the guide's proposed mission layouts map to: cake = cell 2 (three ahead), star = cell 5 (two ahead, one left), rock = cell 10 and target = cell 7 (two ahead, one right). These are coordinate translations of the proposed scenarios, not claims that physical rock clearance or route detection is validated. The example rock detour is 14 → 15 → 11 → 7.
