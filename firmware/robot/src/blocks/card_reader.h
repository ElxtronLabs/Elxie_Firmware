// Code-card reader: the 6 TCRT5000 sensors in the card slot read a 6-cell black/white strip.
//
// Strip cells as printed on the card (top to bottom: b0 b1 b2 b3 b4 P) and the mux channel that
// reads each one: b0 = ch 14, b1 = ch 8, b2 = ch 10, b3 = ch 12, b4 = ch 13, P = ch 11
// (CARD_CHANNELS). Check: the Happy card (11) reads W W B W B B, and P (black) is on ch 11.
// Some robots' slots are built mirror-image (b0 = ch 11 ... P = ch 14): CALIBRATE_CARDS step 4
// ("calcard orient", Forward card in the slot) detects it and saves it with the thresholds.
// White cell = 1. Odd parity over all 6 cells, so "no card" (all black) and an all-white
// card are both invalid. A card counts once it reads the same valid code for
// CARD_DEBOUNCE_MS; the slot must read empty again before the next card counts.
#pragma once
#include <stdint.h>

namespace cards {

// Card codes (printed on the cards: tools/cards/Elxie_Code_Cards.pdf). 12 and 13 (Owl, Turtle) are
// the player cards: main.cpp routes them to profile registration and switching when
// ELXIE_PROFILE_CARD_MASK includes them. 14 and 15 (Oops, Clear) are Card Magic. 0 and 16..31 are free.
enum : uint8_t {
  CARD_START = 1,
  CARD_STOP = 2,
  CARD_FORWARD = 3,
  CARD_BACK = 4,
  CARD_LEFT = 5,
  CARD_RIGHT = 6,
  CARD_SPIN = 7,
  CARD_WAIT = 8,
  CARD_BEEP = 9,
  CARD_LIGHTS = 10,
  CARD_HAPPY = 11,
  CARD_COUNT = 12,       // instruction / control cards are 1..CARD_COUNT-1 (profile registration relies on it)
  CARD_GO = CARD_START,  // code 1 is printed GO: runs the cards
  CARD_OWL = 12,         // player cards (profiles)
  CARD_TURTLE = 13,
  CARD_OOPS = 14,        // Card Magic: remove the last card
  CARD_CLEAR = 15,       // Card Magic: remove all cards
};

constexpr uint8_t NUM_CELLS = 6;
constexpr int8_t NONE = -1;
constexpr int8_t INVALID = -2;

void begin();                   // loads the saved thresholds (after storage::begin)
void poll(uint32_t nowMs);      // every main-loop pass; reads the slot at 50 Hz
int8_t takeEvent();             // a card just went in: its code 0..31, INVALID, or NONE
bool initialScanReady();        // first pattern has settled or the initial read timed out
bool slotEmpty();               // debounced: nothing in the slot
const char* name(uint8_t code); // "Forward", ... ("?" for unused codes)
bool serialCommand(const char* line);  // "cardtest", "calcards", "calcard empty|white|black|save|orient", "cards?"

// Pure helpers (also used by the host tests). cells bit i = cell i (b0..b4, P), 1 = white.
inline uint8_t codeToCells(uint8_t code) {  // the 6 cells printed for a code
  uint8_t d = code & 0x1F, ones = 0;
  for (uint8_t i = 0; i < 5; ++i) ones += (d >> i) & 1;
  return (uint8_t)(d | ((ones & 1) ? 0 : 0x20));  // P makes the count of white cells odd
}
inline uint8_t cellsToCode(uint8_t cells, bool* valid) {
  uint8_t ones = 0;
  for (uint8_t i = 0; i < NUM_CELLS; ++i) ones += (cells >> i) & 1;
  if (valid) *valid = (ones & 1) == 1;
  return cells & 0x1F;
}

}  // namespace cards
