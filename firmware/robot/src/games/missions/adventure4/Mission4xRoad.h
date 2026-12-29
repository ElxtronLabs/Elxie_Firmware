#ifndef MISSION_4X_ROAD_H
#define MISSION_4X_ROAD_H

#include "../Mission.h"

namespace mission
{
// Adventure 4 Road Builders, missions 4.1-4.7 (Game Guide section 6). ELXIE follows a road with its
// line sensors by itself (robot side: src/blocks/road_runner). The robot reports each run (START,
// END with how it ended and how long it followed) and, while following, the heading change and the
// curves driven. This mission judges; values in Adventure4Config.h.
//
// "Counted" runs: a FINISH, or a LOST after following, needs ROAD_MIN_MS of following.
//   4.1 Follow the Line   ★ a run followed ROAD_GOAL_MS (ROAD_GOAL) and a run ended lost ("I'm
//                          lost" when lifted or off the line). ★★ after ★, another run follows
//                          ROAD_GOAL_MS and the child answers yes to "a different spot?" (ROAD_ASK).
//   4.2 Round and Round   ★ one lap in a run (ROAD_LAP_DEG of heading while following). ★★
//                          ROAD_LAPS_BONUS laps in one run.
//   4.3 Build a Road      ★ a counted finish. ★★ a later finish that took ROAD_LONGER_PCT % of the
//                          first finish's time (a longer road).
//   4.4 Road Repair       ★ a counted lost run, then a counted finish (a fix). ★★ after ★, another
//                          fix and the child answers yes to "a different fix?".
//   4.5 Too Fast!         ★ a counted lost run at one speed, then a lap at a lower speed. ★★ also
//                          a lap at a speed one below a speed that left the road (the fastest that works).
//   4.6 Twisty Turn       ★ as 4.5 (judged on its own, decision 2026-12-28). ★★ after ★, laps at
//                          two different speeds.
//   4.7 My Road Trip      ★ a counted finish (checkride). ★★ a counted finish with
//                          ROAD_CURVES_BONUS curves or more.
// ★★ ends the attempt; LEAVE ends it with ★ (none: cancelled). Another approach is not defined for these missions, so only completion and bonus are
// awarded. ROAD_TRY (arg: RoadEnd) for a run that changed nothing. HINT_NUDGE (arg 0) after
// HINT_NUDGE_MS without a run.
// Evidence bits: BASE, BONUS.
class Mission4xRoad : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_BONUS = OBJECTIVE_BONUS;

    explicit Mission4xRoad(MissionId id) : id_(id) {}
    MissionId id() const override { return id_; }
    void begin(Ms now, uint32_t, uint16_t) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    void raise(MissionStep &out, uint8_t stars);
    void live(Ms now, const RoadState &road, MissionStep &out);
    void ended(const RoadEvent &e, MissionStep &out);
    void judgeSpeeds(MissionStep &out);
    MissionId id_;
    uint8_t stars_ = 0;
    bool asking_ = false;
    bool nudged_ = false;
    Ms lastProgress_ = 0;
    // the run going on
    bool running_ = false;
    uint8_t speed_ = 0;
    Ms runStart_ = 0;
    uint8_t laps_ = 0;
    uint8_t curves_ = 0;
    bool goal_ = false;
    // across runs
    uint8_t goalRuns_ = 0;       // 4.1
    bool lostSeen_ = false;      // 4.1
    uint32_t firstFinishMs_ = 0; // 4.3
    bool broken_ = false;        // 4.4: a counted lost run since the last fix
    uint8_t fixes_ = 0;          // 4.4
    uint8_t lapSpeeds_ = 0;      // 4.5 / 4.6: bit per speed with a lap
    uint8_t failSpeeds_ = 0;     // 4.5 / 4.6: bit per speed that left the road
    bool lapAfterFail_ = false;  // 4.5 / 4.6: a lap at a speed below one that had already failed
};
} // namespace mission

#endif // MISSION_4X_ROAD_H
