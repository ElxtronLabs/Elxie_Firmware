#ifndef MISSION_2X_CARD_MAGIC_H
#define MISSION_2X_CARD_MAGIC_H

#include "../Mission.h"
#include "Adventure2Rules.h"

namespace mission
{
// Missions 2.1-2.6 (Game Guide section 4: Card Magic), one class for the six: the rules differ
// only in adv2::Session::finish. The mission never drives: the robot side (src/blocks/card_magic)
// builds and runs the card program and reports CardEvents in the observation.
//
//   ADD / OOPS / CLEAR  -> CARD_ADDED / CARD_REFUSED / CARD_REMOVED / CARDS_CLEARED (the robot keeps
//                          its program in step with these replies)
//   RUN_DONE            -> CARD_RESULT (adv2::Msg), CARD_STARS when a run won, CARD_ASK in 2.4
//   ANSWER (2.4)        -> CARD_RESULT, CARD_STARS
//   CARD_SECRET         -> 2.4: which secret program the next GO runs (at the start and after each run)
//   The bonus ends the attempt at once, with whatever else was earned. The second star does not: the
//   child can go on. LEAVE ends it with the stars earned so far; with none, the robot cancels the
//   attempt (nothing is saved).
class Mission2xCardMagic : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_ANOTHER = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_BONUS = OBJECTIVE_BONUS;

    explicit Mission2xCardMagic(MissionId id) : id_(id) {}
    MissionId id() const override { return id_; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finishIf(MissionStep &out, bool leaving) const;
    MissionId id_;
    adv2::Session s_;
    bool announced_ = false;
};
} // namespace mission

#endif // MISSION_2X_CARD_MAGIC_H
