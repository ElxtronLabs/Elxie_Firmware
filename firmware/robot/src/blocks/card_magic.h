// Card Magic: the robot side of Adventure 2 (missions 2.1-2.6, Game Guide section 4).
// Started from the robot's Games menu (Adventure 2) for the active child. The rules, the stars and
// saving belong to the mission engine (games/missions/adventure2, MissionRunner + the profile store);
// this module only handles the cards and runs the programs on the grid mat.
//
//   In a mission   action cards = add a step (max 5); OOPS = remove the last; CLEAR = remove all;
//                  STOP does nothing; GO card, head tap or remote A = run; remote B = leave
//                  (the stars earned so far are saved first)
//   Running        Forward = one grid square, Left/Right = quarter turn (gyro). ELXIE starts on
//                  square 14 facing up. Head tap or remote B = stop; remote A+B, lift/tilt = safety stop.
//   2.4            no cards: the screen lists ELXIE's plan, GO runs it; then a pat or GO again within 15 s = guessed right
#pragma once
#include <stdint.h>

namespace mission {
class ProfilePort;
class ProgressPort;
}

namespace cardmagic {

void begin(mission::ProfilePort* profile, mission::ProgressPort* progress);  // null: unavailable
bool active();               // Card Magic is showing (Blocks mode is on)
void start(uint8_t missionId);  // from the menu (mission::MissionId 5..10)
void end();                  // leaving Blocks mode: unfinished play is cancelled
void onCard(int8_t ev);      // a card went in while active (code, or cards::INVALID)
void tick(uint32_t dtMs);    // from app::tick while active
void service();              // every Blocks loop pass, also when not active: finishes a pending save
bool savePending();          // a result is being saved (a profile switch must wait)
bool takeLeave();            // true once when Card Magic is done (back to the menu)

}  // namespace cardmagic
