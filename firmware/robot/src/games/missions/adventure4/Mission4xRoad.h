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
// "Counted" runs: a FINISH, a LOST or a BLOCKED after following, needs ROAD_MIN_MS of following.
// ★ first star, ★2 second star, ★3 bonus (Star Guide for Adventures 3 and 4).
//   4.1 Follow the Line   ★ a run followed ROAD_GOAL_MS (ROAD_GOAL) and a run ended lost ("I'm
//                          lost" when lifted or off the line). ★2 a counted run ended BLOCKED (a hand:
//                          ROAD_BLOCK) and the next run followed ROAD_RESUME_MS. ★3 after ★, another run
//                          follows ROAD_GOAL_MS and the child answers yes to "a different spot?" (ROAD_ASK).
//   4.2 Round and Round   ★ one lap in a run (from start line to start line, else ROAD_LAP_DEG of heading). ★2 a lap in
//                          each direction. ★3 ROAD_LAPS_BONUS laps in one run.
//   4.3 Build a Road      ★ a counted finish. ★2 a counted finish with ROAD_CURVES_BEND curves or more.
//                          ★3 a later finish that took ROAD_LONGER_PCT % of the first finish's time.
//   4.4 Road Repair       ★ a counted lost run, then a counted finish (a fix). ★2 before that finish
//                          a second lost run got ROAD_FURTHER_MS further than the first (two breaks).
//                          ★3 after ★, another fix and the child answers yes to "a different fix?".
//   4.5 Too Fast!         ★ a counted lost run at one speed, then a lap at a lower speed. ★2 any
//                          counted lost run that came after a lap at a lower speed in this attempt.
//                          ★3 a lap at the speed just below one that has already failed.
//   4.6 Twisty Turn       ★ as 4.5 (judged on its own, decision 2026-12-28). ★2 a lap in each
//                          direction, at any speeds. ★3 with ★, laps at two different speeds, or a
//                          Slow lap after both Medium and Fast left (a tight circle: only Slow stays).
//   4.7 My Road Trip      ★ a counted finish (checkride). ★2 on the way a hand stopped ELXIE (toll
//                          gate: BLOCKED, ROAD_BLOCK) and the next run went on to the finish. ★3 a
//                          counted finish with ROAD_CURVES_BONUS curves or more. The runs before and
//                          after a toll gate are one trip: following time and curves add up.
// ROAD_STARS (arg: stars so far) whenever the stars go up. A second star's goal met before ★ is
// remembered (ROAD_EXTRA) and awarded together with ★. 4.1-4.4: ★3 ends the attempt. 4.5-4.7: only all
// three stars end it, so that ★2 can still be won after ★3. LEAVE ends it with the stars so far (none:
// cancelled). ROAD_TRY (arg: RoadEnd) for a run that changed nothing. HINT_NUDGE
// (arg 0) after HINT_NUDGE_MS without a run.
// Evidence bits: BASE, OTHER, BONUS.
class Mission4xRoad : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_OTHER = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_BONUS = OBJECTIVE_BONUS;

    explicit Mission4xRoad(MissionId id) : id_(id) {}
    MissionId id() const override { return id_; }
    void begin(Ms now, uint32_t, uint16_t) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    void finish(MissionStep &out) const;
    void earn(MissionStep &out, uint8_t objectives);
    void lap(int32_t turned, MissionStep &out);
    void live(Ms now, const RoadState &road, MissionStep &out);
    void ended(const RoadEvent &e, MissionStep &out);
    MissionId id_;
    uint8_t met_ = 0;      // objectives met, also before the win
    uint8_t evidence_ = 0; // objectives earned in this attempt (always with the win)
    bool asking_ = false;
    bool nudged_ = false;
    Ms lastProgress_ = 0;
    // the run going on
    bool running_ = false;
    uint8_t speed_ = 0;
    Ms runStart_ = 0;
    uint8_t laps_ = 0;
    uint8_t marks_ = 0;          // start line crossings seen in this run
    bool lined_ = false;         // this run has crossed the start line: laps are counted there
    int32_t lapFrom_ = 0;        // turnDeg where this lap began
    uint8_t curves_ = 0;
    bool goal_ = false;
    bool resumed_ = false;       // 4.1 / 4.7: this run goes on after a hand stopped the last one
    // across runs
    bool blocked_ = false;       // 4.1 / 4.7: the last run was stopped by a hand
    uint32_t tripMs_ = 0;        // 4.7: following time before the toll gate(s) of this trip
    uint8_t tripCurves_ = 0;     // 4.7: curves before them
    uint8_t lapDirs_ = 0;        // 4.2 / 4.6: 1 = a lap turning left, 2 = turning right
    uint8_t goalRuns_ = 0;       // 4.1
    bool lostSeen_ = false;      // 4.1
    uint32_t firstFinishMs_ = 0; // 4.3
    bool broken_ = false;        // 4.4: a counted lost run since the last fix
    uint32_t brokenMs_ = 0;      // 4.4: how far the furthest of those got
    bool further_ = false;       // 4.4: one got further than an earlier one
    uint8_t lapSpeeds_ = 0;      // 4.5 / 4.6: bit per speed with a lap
    uint8_t failSpeeds_ = 0;     // 4.5 / 4.6: bit per speed that left the road
};
} // namespace mission

#endif // MISSION_4X_ROAD_H
