// Bat Ears: the robot side of Adventure 3 (missions 3.1-3.5, Game Guide section 5: ELXIE Can See!).
// Started from the robot's Games menu (Adventure 3) for the active child, in Blocks mode like Card
// Magic. Here ELXIE drives and acts by itself; the rules, the stars and saving belong to the mission
// engine (games/missions/adventure3, MissionRunner + the profile store), which judges what ELXIE did.
//
//   3.1 Peekaboo!   ELXIE rolls forward slowly and stops, surprised, when something is within
//                   SEE_CM (20 cm); it rolls on a moment after it has gone.
//   3.2 Freeze!     Echo Discovery first. Then ELXIE moves a little forward and back (green light)
//                   and freezes while a hand is in front (red light).
//   3.3-3.5 Rules   the rule picker: "IF something in front THEN <action>". Joystick left/right or
//                   head tap = next action, A = send. With the app connected the child may
//                   play there instead (it joins; else the remote plays). In 3.3 and 3.4 ELXIE then rolls forward and does the action
//                   when something is in front; in 3.5 it stands still and guards.
//   3.4 Silly Rules the mission gives a scene ("A monster!"), the child picks what ELXIE should do and
//                   acts it out. A clear road: nothing may be in front; after CLEAR_ROAD_MS of rolling
//                   ELXIE does the action.
//   Remote B        from a running rule: back to the picker. Otherwise: leave the mission (the stars
//                   earned so far are saved first).
//   Safety          ELXIE always stops at BAT_SAFETY_CM, also with a beep or face rule; it stops and
//                   waits after BAT_ROLL_MAX_MS without seeing anything (tap or A goes on), when it is
//                   lifted or tilted while driving, and with remote A + B held. The cliff guard stays on.
#pragma once
#include <stdint.h>

#include "../games/missions/RuleMissionView.h"

namespace mission {
class ProfilePort;
class ProgressPort;
}

namespace batears {

void begin(mission::ProfilePort* profile, mission::ProgressPort* progress);  // null: unavailable
bool active();                 // Bat Ears is showing (Blocks mode is on)
void start(uint8_t missionId); // from the menu (mission::MissionId 11..15 = 3.1..3.5)
void end();                    // leaving Blocks mode: unfinished play is cancelled
void onCard(int8_t ev);        // cards play no part in Adventure 3 (ignored)
void tick(uint32_t dtMs);      // from app::tick while active
void service();                // every Blocks loop pass, also when not active: finishes a pending save
bool savePending();            // a result is being saved (a profile switch must wait)
bool takeLeave();              // true once when Bat Ears is done (back to the menu)

// 3.3-3.5 in the app (contracts/product/MISSION_RULES.md). False: not this attempt, not now, or the app
// does not play. The commands are the child's buttons; the mission engine judges as with the remote.
void setAppLink(bool up);                         // an app that plays these missions is there
bool appState(mission::RuleMissionView& out);     // the state now; false when no rule mission is open
bool takeAppState(mission::RuleMissionView& out); // true once per change: tell the app
bool appJoin(uint32_t attempt);
bool appRule(uint32_t attempt, uint8_t action);   // action = mission::RuleAction
bool appInput(uint32_t attempt, mission::RuleInput input);

}  // namespace batears
