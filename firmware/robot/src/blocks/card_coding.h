// Card Coding mode: screen-free coding with the code cards. Opened from the robot's menu
// ("Card Coding", remote). Inside it:
//   action cards            -> add a step (max CARD_MAX_STEPS)
//   GO card, head pad or remote A -> run the steps. Head pad or remote A also stops a run.
//   STOP card               -> stop the program and motors, keep the steps
//   Oops / Clear cards      -> remove the last step / all steps while idle
//   remote B                -> back to the menu (steps kept until power-off)
// GO is code 1 (printed START before Dec 2026). Cards outside Card Coding / Card Magic do nothing.
// The steps are compiled to a Blocks program (card_program) and run on the Blocks VM, so the
// usual safety stops (remote A + B, lift / tilt) apply.
#pragma once
#include <stdint.h>

namespace cardcode {

bool active();            // Card Coding is showing (Blocks mode is on)
void start();             // opened from the menu (keeps any steps from before)
void end();               // leaving Blocks mode (steps are kept)
void onCard(int8_t ev);   // a card went in while active (code, or cards::INVALID)
void tick(uint32_t dtMs); // from app::tick while active (after the safety stops)
bool takeLeave();         // true once when the child asks to go back to the menu

}  // namespace cardcode
