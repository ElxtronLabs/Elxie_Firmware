// Card Coding: turns a list of action cards into an Elxie Blocks program image (.elxb), so a
// card program runs on the same VM as an app program, with the same safety stops.
// Portable C++ (no Arduino), so the host tests can build and validate it.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cardprog {

// steps: card codes 3..11 (cards::CARD_FORWARD .. CARD_HAPPY). Returns the image size, or 0
// if it doesn't fit in `cap` or a step is not an action card.
size_t build(const uint8_t* steps, uint8_t count, uint8_t* out, size_t cap, uint8_t driveSpeed = 50,
             uint8_t driveSecs = 1);

const char* stepName(uint8_t code);  // short OLED name of an action card

}  // namespace cardprog
