#ifndef ADVENTURE2_RULES_H
#define ADVENTURE2_RULES_H

#include <stdint.h>

#include "../MissionTypes.h"

// Adventure 2 "Card Magic" (missions 2.1-2.6, Game Guide section 4): the rules of one attempt.
// Pure C++: the mission (Mission2xCardMagic) feeds it card events and run reports; the robot side
// (src/blocks/card_magic) runs the programs on the grid mat. Every run starts on square 14 facing up.
//
// Each winning run meets one or more objectives (OBJECTIVE_*); an attempt collects them. The bonus ends
// the attempt, the second star never does.

namespace mission
{
namespace adv2
{
constexpr uint8_t kMissions = 6;
constexpr uint8_t kMaxSteps = CARD_PROGRAM_MAX;
constexpr uint8_t kStartSquare = 14;

// Card codes used as steps (same numbers as the printed cards).
enum Step : uint8_t { FORWARD = 3, BACK = 4, LEFT = 5, RIGHT = 6, SPIN = 7, WAIT = 8, BEEP = 9, LIGHTS = 10, HAPPY = 11 };
bool isStep(uint8_t code);
bool allowed(uint8_t code); // Back is not used on the grid
const char *stepName(uint8_t code);

// Mission squares (Game Guide, start 14 facing up)
constexpr uint8_t kCakeSquare = 2;   // 2.3: 3 squares ahead
constexpr uint8_t kStarSquare = 5;   // 2.5: 2 ahead, 1 left
constexpr uint8_t kRockSquare = 10;  // 2.6: 1 ahead
constexpr uint8_t kTargetSquare = 11; // 2.6: 1 ahead, 1 right

struct MissionInfo
{
    const char *id;     // "2.1"
    const char *title;  // "Dance Party"
    const char *goal;   // one screen line
    bool childProgram;  // false: 2.4 runs ELXIE's secret program
};
const MissionInfo &info(uint8_t index); // 0..5 = 2.1..2.6

// 2.4 secret programs (all stay on the mat from 14 facing up).
constexpr uint8_t kSecrets = 3;
uint8_t secretProgram(uint8_t index, uint8_t *out);

enum Refusal : uint8_t { REFUSED_FULL, REFUSED_NOT_ALLOWED, REFUSED_NOT_NOW, REFUSED_EMPTY };
enum AddResult : uint8_t { ADDED, FULL, NOT_ALLOWED, NOT_NOW };

// What a run (or a 2.4 answer) showed. Text for the screen: msgBig / msgSmall.
enum Msg : uint8_t
{
    MSG_NONE,
    MSG_OFF_MAT, MSG_STOPPED,
    MSG_DANCE_MORE, MSG_DANCE_WIN, MSG_DANCE_SWAP, MSG_DANCE_BONUS,
    MSG_MIX_MORE, MSG_MIX_NOW, MSG_MIX_OOPS, MSG_MIX_WIN, MSG_MIX_FIVE, MSG_MIX_BONUS,
    MSG_CAKE_MISS, MSG_CAKE_WIN, MSG_CAKE_HAPPY, MSG_CAKE_BONUS,
    MSG_GUESS_ASK, MSG_GUESS_NO, MSG_GUESS_YES, MSG_GUESS_BONUS,
    MSG_STAR_MISS, MSG_STAR_TURN, MSG_STAR_WIN, MSG_STAR_UP, MSG_STAR_BONUS,
    MSG_ROCK_BUMP, MSG_ROCK_MISS, MSG_ROCK_WIN, MSG_ROCK_PARTY, MSG_ROCK_BONUS,
    MSG_COUNT
};
const char *msgBig(uint8_t msg);
const char *msgSmall(uint8_t msg);

struct Verdict
{
    bool win = false;
    uint8_t evidence = 0; // OBJECTIVE_* bits this run met, 0 = no win
    uint8_t stars = 0;    // objectiveStars(evidence)
    uint8_t msg = MSG_NONE;
    bool askGuess = false;
};

class Session
{
public:
    // index 0..5 = 2.1..2.6. saved: what memory() was when this child first stored one; 0 = none.
    // seed: picks the 2.4 program that comes first.
    void begin(uint8_t index, uint16_t saved = 0, uint32_t seed = 0);
    uint8_t index() const { return index_; }

    AddResult add(uint8_t code);
    bool oops(); // false if there was nothing to remove
    void clear();
    uint8_t count() const { return count_; }
    const uint8_t *steps() const { return steps_; }
    bool oopsUsed() const { return oopsUsed_; }

    uint8_t nextSecret() const { return secret_; }       // 2.4: the program the next GO runs
    uint8_t program(uint8_t *out) const;                 // the program GO runs now

    Verdict finish(const CardRun &r);
    Verdict answer(bool guessedRight); // 2.4, after finish() asked
    uint8_t evidence() const { return evidence_; }       // objectives met in this attempt
    uint8_t stars() const { return objectiveStars(evidence_); }
    // What later runs and attempts compare with. 2.1: the first successful three-card dance (one card
    // code per 4 bits); 2.6: the celebration that earned the second star (card code). 0 = none yet.
    uint16_t memory() const { return memory_; }

private:
    static bool sameSeq(const uint8_t *a, uint8_t na, const uint8_t *b, uint8_t nb);
    static bool sameCards(const uint8_t *a, uint8_t na, const uint8_t *b, uint8_t nb);
    static bool sameDance(uint16_t packed, const uint8_t *steps);
    Verdict result(uint8_t evidence, uint8_t msg);

    uint8_t index_ = 0;
    uint8_t steps_[kMaxSteps] = {};
    uint8_t count_ = 0;
    bool oopsUsed_ = false;
    uint8_t evidence_ = 0;
    uint16_t memory_ = 0;
    static constexpr uint8_t kKeep = 8;
    uint8_t dance_[kKeep][kMaxSteps] = {};
    uint8_t danceLen_[kKeep] = {};
    uint8_t dances_ = 0;
    uint8_t reordered_[2][kMaxSteps] = {};
    uint8_t reorderedLen_[2] = {};
    uint8_t reorders_ = 0;
    uint8_t secret_ = 0;
    uint8_t lastSecret_ = 0xFF;
    uint8_t guessedMask_ = 0;
    uint8_t route_[2][kMaxSteps + 1] = {}; // squares crossed: a Beep on the way is not another route
    uint8_t routeLen_[2] = {};
    uint8_t routes_ = 0;
};
} // namespace adv2
} // namespace mission

#endif // ADVENTURE2_RULES_H
