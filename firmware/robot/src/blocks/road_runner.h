// Road Runner: the robot side of Adventure 4 (missions 4.1-4.7, Game Guide section 6: Road Builders).
// Started from the robot's Games menu (Adventure 4) for the active child, in Blocks mode like Card
// Magic. ELXIE follows a road with its 8 line sensors by itself; the rules, the stars and saving
// belong to the mission engine (games/missions/adventure4, MissionRunner + the profile store).
//
//   Ready     "Put me on the road" / "pat to go". Place ELXIE on the line, then head tap or remote A
//             starts a run. 4.5 / 4.6: joystick left/right first picks the speed (Slow / Medium / Fast;
//             the speed cards later), after one learning lap that measures the circle.
//   Run       ELXIE follows the line. It stops:
//               lost      no line for ROAD_LOST_MS (it left the road, or was lifted): "I'm lost"
//               finish    on the finish pad (ROAD_PAD_SENSORS black for ROAD_PAD_MS)
//               B         the child stopped it
//               safety    something within ROAD_SAFETY_CM in front, A + B held, or tilted while driving
//             and the next run starts again from Ready. Nothing resumes by itself.
//             Something in front is also the 4.1 roadblock and the 4.7 toll gate: hand away, then a
//             pat goes on (a new run; the mission joins the two).
//   Remote B  in a run: stop it. In Ready: leave the mission (the stars earned so far are saved first).
#pragma once
#include <stdint.h>

namespace mission {
class ProfilePort;
class ProgressPort;
}

namespace roadrun {

void begin(mission::ProfilePort* profile, mission::ProgressPort* progress);  // null: unavailable
bool active();                 // Road Runner is showing (Blocks mode is on)
void start(uint8_t missionId); // from the menu (mission::MissionId 16..22 = 4.1..4.7)
void end();                    // leaving Blocks mode: unfinished play is cancelled
void onCard(int8_t ev);        // no cards in Adventure 4 yet (speed cards later): ignored
void tick(uint32_t dtMs);      // from app::tick while active
void service();                // every Blocks loop pass, also when not active: finishes a pending save
bool savePending();            // a result is being saved (a profile switch must wait)
bool takeLeave();              // true once when Road Runner is done (back to the menu)

}  // namespace roadrun
