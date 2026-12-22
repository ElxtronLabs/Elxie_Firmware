// Adventure 2 "Card Magic" (missions 2.1-2.6, Game Guide section 4): the rules only.
// Portable C++17: no Arduino, no hardware, no storage. The robot side (src/blocks/card_magic.*)
// feeds it the cards and what really happened when the program ran (which steps finished, the
// grid squares ELXIE crossed); it decides win / bonus. Tested on the PC: test_host/adventure2.
//
// Grid: 4 x 4 squares numbered 1-16 from the top left; every attempt starts on square 14
// facing up the mat (grid::Nav). Stars: 1 = win, 3 = win + bonus (the guide's "another way"
// second star is not defined per mission yet). Best stars per mission are kept by the caller.
#pragma once
#include <stdint.h>

namespace adv2 {

constexpr uint8_t kMissions = 6;
constexpr uint8_t kMaxSteps = 5;         // the program strip holds 5 cards
constexpr uint8_t kStartSquare = 14;     // facing up
constexpr uint8_t kMaxPath = kMaxSteps + 1;

// Card codes used as steps (same numbers as the printed cards).
enum Step : uint8_t { FORWARD = 3, BACK = 4, LEFT = 5, RIGHT = 6, SPIN = 7, WAIT = 8, BEEP = 9, LIGHTS = 10, HAPPY = 11 };
bool isStep(uint8_t code);
bool allowed(uint8_t code);  // Back is not used on the grid (no "one square back" yet)
const char* stepName(uint8_t code);

struct MissionInfo {
  const char* id;        // "2.1"
  const char* title;     // "Dance Party"
  const char* goal;      // one line for the screen
  bool childProgram;     // false: 2.4 runs ELXIE's secret program
};
const MissionInfo& info(uint8_t mission);  // 0..5 = 2.1..2.6

// Mission squares (from the Game Guide, start 14 facing up)
constexpr uint8_t kCakeSquare = 2;    // 2.3: 3 squares ahead
constexpr uint8_t kStarSquare = 5;    // 2.5: 2 ahead, 1 left
constexpr uint8_t kRockSquare = 10;   // 2.6: 1 ahead
constexpr uint8_t kTargetSquare = 7;  // 2.6: 2 ahead, 1 right

// What the robot reports after a run.
struct RunReport {
  uint8_t steps[kMaxSteps];  // the program that was started
  uint8_t count = 0;
  uint8_t done = 0;          // steps that finished (== count: the program ran to the end)
  uint8_t path[kMaxPath];    // squares, from the start square, one per finished Forward
  uint8_t pathLen = 0;
  bool offMat = false;       // stopped because a Forward would leave the mat
  bool completed() const { return count > 0 && done == count && !offMat; }
  uint8_t finalSquare() const { return pathLen ? path[pathLen - 1] : 0; }
};

struct Verdict {
  bool win = false;
  bool bonus = false;
  uint8_t stars = 0;          // of this attempt: 0, 1 or 3
  const char* big = "";       // screen text
  const char* small = "";
  bool askGuess = false;      // 2.4: ask "was your guess right?" next
};

enum AddResult : uint8_t { ADDED, FULL, NOT_ALLOWED, NOT_NOW };

// One mission being played (from choosing it in the menu until leaving it). Remembers what
// the bonus rules need across attempts (2.2 dances, 2.4 guesses, 2.5 routes).
class Session {
 public:
  void begin(uint8_t mission);
  uint8_t mission() const { return mission_; }

  // Building the program (cards). Oops = remove the last card, Clear = remove all.
  AddResult add(uint8_t code);
  bool oops();                     // false if there was nothing to remove
  void clear();
  uint8_t count() const { return count_; }
  const uint8_t* steps() const { return steps_; }
  bool oopsUsed() const { return oopsUsed_; }

  // GO: the program to run (2.4: the next secret program). 0 steps = nothing to run.
  uint8_t program(uint8_t* out) const;

  // After the run (or when it stopped).
  Verdict finish(const RunReport& r);
  // 2.4 after finish(): the child answered (pat = yes, no pat = no).
  Verdict answer(bool guessedRight);

  uint8_t bestStars() const { return best_; }  // this session

 private:
  static bool sameSeq(const uint8_t* a, uint8_t na, const uint8_t* b, uint8_t nb);
  static bool sameCards(const uint8_t* a, uint8_t na, const uint8_t* b, uint8_t nb);  // same multiset
  Verdict result(bool win, bool bonus, const char* big, const char* small);

  uint8_t mission_ = 0;
  uint8_t steps_[kMaxSteps] = {};
  uint8_t count_ = 0;
  bool oopsUsed_ = false;
  uint8_t best_ = 0;
  // 2.2: completed dances (programs of 2+ cards), and the card sets already reordered
  static constexpr uint8_t kKeep = 8;
  uint8_t dance_[kKeep][kMaxSteps] = {};
  uint8_t danceLen_[kKeep] = {};
  uint8_t dances_ = 0;
  uint8_t reordered_[2][kMaxSteps] = {};
  uint8_t reorderedLen_[2] = {};
  uint8_t reorders_ = 0;
  // 2.4: which secret program runs next, which were guessed right
  uint8_t secret_ = 0;
  uint8_t lastSecret_ = 0xFF;
  uint8_t guessedMask_ = 0;
  // 2.5: winning routes
  uint8_t route_[2][kMaxSteps] = {};
  uint8_t routeLen_[2] = {};
  uint8_t routes_ = 0;
};

// 2.4 secret programs (all stay on the mat from 14 facing up).
constexpr uint8_t kSecrets = 3;
uint8_t secretProgram(uint8_t index, uint8_t* out);

}  // namespace adv2
