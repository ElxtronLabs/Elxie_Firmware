#ifndef MISSION_12_GO_STOP_H
#define MISSION_12_GO_STOP_H

#include "../Mission.h"
#include "../MotionClassifier.h"

namespace mission
{
// Mission 1.2 Go & Stop (Game Guide): ELXIE shows GO (green) or STOP (red); the child drives on GO
// and lets go on STOP. A round is one GO then one STOP.
//
//   Clean round: on GO the child sustained driving (ACTION_HOLD_MS at ACTION_MIN_OUT or more),
//   starting within GOSTOP_REACT_MS; on STOP the wheels were still within GOSTOP_STOP_GRACE_MS and
//   stayed still until STOP ended. A missed round is shown kindly, counts for nothing and is
//   simply played again: there is no game over.
//   ★   5 clean rounds.
//   ★★  in one of the clean rounds the child drove backward (ACTION_HOLD_MS) while GO was shown.
//   ★★★ 3 clean rounds in a row (with no miss between them) at any point.
// The signal lengths vary with the attempt (seeded, so tests repeat).
class Mission12GoStop : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_REVERSE = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_STREAK = OBJECTIVE_BONUS;
    static constexpr uint8_t HINT_GO = 0;   // HINT_NUDGE arg: drive when it is green
    static constexpr uint8_t HINT_STOP = 1; // ... and let go when it is red

    MissionId id() const override { return MissionId::M1_2; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    enum class State : uint8_t { GAP, GO, STOP };
    uint32_t next(uint32_t lo, uint32_t hi);
    void endRound(Ms now, FeedbackKind result, MissionStep &out);

    State state_ = State::GAP;
    Ms until_ = 0;          // end of the gap or of the signal
    Ms signalStart_ = 0;
    uint32_t rng_ = 1;
    // GO
    Ms movingSince_ = 0;    // 0 = not moving now
    bool goOk_ = false;
    Ms backSince_ = 0;      // 0 = not driving backward now
    bool backward_ = false; // drove backward during this GO
    // STOP
    Ms lastActive_ = 0;     // last time the wheels were not still
    // score
    uint8_t clean_ = 0;
    uint8_t streak_ = 0;
    uint8_t bestStreak_ = 0;
    bool reversed_ = false; // a clean round was driven backward
    uint8_t misses_ = 0;    // in a row
};
} // namespace mission

#endif // MISSION_12_GO_STOP_H
