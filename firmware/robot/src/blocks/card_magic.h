// Card Magic: Adventure 2 missions 2.1-2.6 on the grid mat (Game Guide section 4).
// Opened from the robot's menu ("Card Magic"). Rules: src/games/missions/adventure2.*.
//
//   Mission list   joystick up/down or tap = next, A / stick / hold = choose, B = back to the menu
//   In a mission   action cards = add a step (max 5); OOPS = remove the last; CLEAR or STOP =
//                  remove all; GO card, head tap or remote A = run; remote B = back to the list
//   Running        Forward = one grid square, Left/Right = quarter turn; head tap or remote B =
//                  stop; remote A+B, lift/tilt = safety stop. ELXIE starts on square 14 facing up.
//   2.4            no cards: GO runs a secret program; then "pat my head" within 8 s = guessed right
// Best stars per mission are saved on the robot (/adv2.bin) until child profiles exist.
#pragma once
#include <stdint.h>

namespace cardmagic {

bool active();             // Card Magic is showing (Blocks mode is on)
void start();              // opened from the menu: the mission list
void end();                // leaving Blocks mode: stops anything running
void onCard(int8_t ev);    // a card went in while active (code, or cards::INVALID)
void tick(uint32_t dtMs);  // from app::tick while active
bool takeLeave();          // true once when the child goes back to the menu
uint8_t bestStars(uint8_t mission);  // saved, 0..3

}  // namespace cardmagic
