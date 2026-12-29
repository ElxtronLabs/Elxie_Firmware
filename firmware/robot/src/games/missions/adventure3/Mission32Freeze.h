#ifndef MISSION_32_FREEZE_H
#define MISSION_32_FREEZE_H

#include "../Mission.h"
#include "SightTracker.h"

namespace mission
{
// Mission 3.2 Freeze! (Game Guide section 5): Red Light, Green Light with ELXIE as the player.
// ELXIE moves by itself (robot side: src/blocks/bat_ears, a little forward and back); a hand in
// front of the sensor is the red light and ELXIE must freeze; hand away is green.
//
//   A round is one red light held at least FREEZE_RED_MIN_MS (shorter ones are not rounds), judged
//   when the hand goes away. Correct: ELXIE was driving, saw the hand at SEE_LATE_CM or farther,
//   was at rest within SEE_FREEZE_MS and stayed still until the hand went -> FREEZE_OK (arg: round).
//   Otherwise FREEZE_MISS (arg: round), with SENSE_TOO_CLOSE first when the hand came in too close.
//   After FREEZE_ROUNDS rounds: FREEZE_GAME (arg: correct rounds) and a new game starts.
//   ★   a game with FREEZE_WIN or more correct rounds -> SENSE_STARS 1.
//   Second star: a won game with at least one correct round in which ELXIE was rolling backward.
//   Bonus: two games won in a row, the attempt ends. A lost game breaks the run.
//   SENSE_STARS (arg: stars so far) whenever the stars go up.
//   LEAVE ends the attempt with the stars so far (none: cancelled).
//   HINT_NUDGE (arg 0) after HINT_NUDGE_MS without a round.
// Evidence bits: BASE, BACKWARD, TWICE.
class Mission32Freeze : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_BACKWARD = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_TWICE = OBJECTIVE_BONUS;

    MissionId id() const override { return MissionId::M3_2; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    SightTracker sight_;
    uint8_t round_ = 0;   // rounds played in this game
    uint8_t correct_ = 0; // correct rounds in this game
    bool backward_ = false; // a correct round in this game caught ELXIE going backward
    bool lastWon_ = false;
    uint8_t evidence_ = 0; // objectives met in this attempt
    bool nudged_ = false;
    Ms lastProgress_ = 0;
};
} // namespace mission

#endif // MISSION_32_FREEZE_H
