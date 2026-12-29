#ifndef MISSION_31_PEEKABOO_H
#define MISSION_31_PEEKABOO_H

#include "../Mission.h"
#include "SightTracker.h"

namespace mission
{
// Mission 3.1 Peekaboo! (Game Guide section 5). ELXIE rolls forward slowly by itself (robot side:
// src/blocks/bat_ears); the child puts a hand in front and ELXIE stops and looks surprised.
//
//   A peekaboo: while ELXIE was driving, something came within SEE_CM (first seen at SEE_LATE_CM or
//   farther) and the wheels were at rest within SEE_FREEZE_MS -> SENSE_SEEN (arg: count).
//   Closer than SEE_LATE_CM when first seen -> SENSE_TOO_CLOSE, not counted.
//   ★   PEEKABOO_WIN peekaboos -> SENSE_STARS 1, then SENSE_ASK "two different things?"
//   Bonus: the child answers yes (the robot cannot tell a hand from a book, so it asks). A "no" plays
//       on; every later peekaboo asks again. LEAVE ends the attempt with ★ (none: cancelled).
//   Second star: one counted peekaboo held PEEKABOO_LONG_MS, judged when the thing goes. Before ★ it
//       is remembered (SENSE_EXTRA) and awarded together with ★. ELXIE asks as soon as it stops from the
//       3rd peekaboo on, so the long one is done on the 1st or 2nd (Star Guide, "Watch out").
//   HINT_NUDGE (arg 0) after HINT_NUDGE_MS without a peekaboo.
// Evidence bits: BASE, LONG, DIFFERENT.
class Mission31Peekaboo : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_LONG = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_DIFFERENT = OBJECTIVE_BONUS;

    MissionId id() const override { return MissionId::M3_1; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    void earn(MissionStep &out, uint8_t objectives);
    SightTracker sight_;
    uint8_t count_ = 0;
    uint8_t met_ = 0;      // objectives met, also before the win
    uint8_t evidence_ = 0; // objectives earned in this attempt (always with the win)
    bool asking_ = false;
    bool nudged_ = false;
    Ms lastProgress_ = 0;
};
} // namespace mission

#endif // MISSION_31_PEEKABOO_H
