#ifndef MISSION_11_ZOOM_ZOOM_H
#define MISSION_11_ZOOM_ZOOM_H

#include "../Mission.h"
#include "../MotionClassifier.h"

namespace mission
{
// Mission 1.1 Zoom Zoom (Game Guide): drive with the joystick; ELXIE notices forward, back, left,
// right and stop (letting go). Bonus: the playful spin.
//
//   ★   all five actions observed. An action is wheel output the gate accepted, held for
//       ACTION_HOLD_MS at or above ACTION_MIN_OUT. Stop counts only after the child has moved,
//       held STOP_HOLD_MS.
//   ★★  the first driving action differs from the one that opened the child's first successful run
//       (remembered with that run; a child who completed 1.1 before it was recorded sets it next time).
//   ★★★ the spin was also observed (turning on the spot by about a full turn on the gyro). It may
//       happen at any time before the fifth action completes the mission.
// Memory: the first run's opening Action + 1.
class Mission11ZoomZoom : public Mission
{
public:
    enum Action : uint8_t { FORWARD = 0, BACKWARD, LEFT, RIGHT, STOP, SPIN, ACTION_COUNT };
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_OPENING = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_SPIN = OBJECTIVE_BONUS;

    MissionId id() const override { return MissionId::M1_1; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    static constexpr uint8_t BASE_MASK = (1u << FORWARD) | (1u << BACKWARD) | (1u << LEFT) | (1u << RIGHT) | (1u << STOP);
    void markSeen(Action a, Ms now, MissionStep &out);
    void trackSpin(Ms now, const Observation &obs);
    void hints(Ms now, MissionStep &out);

    uint8_t seen_ = 0;       // bit per Action
    uint8_t opening_ = 0;    // this run's first driving action + 1, 0 = none yet
    uint16_t saved_ = 0;     // the same for the child's first successful run
    Motion current_ = Motion::REST;
    Ms currentSince_ = 0;
    bool moved_ = false;     // some direction was recognised, so a rest now is a stop
    Ms lastStep_ = 0;
    int32_t spinMilliDeg_ = 0; // signed, gyro integral while turning on the spot
    Ms notSpinningSince_ = 0;
    Ms lastProgress_ = 0;
    uint8_t hintLevel_ = 0;  // 0 none, 1 nudged, 2 example shown
};
} // namespace mission

#endif // MISSION_11_ZOOM_ZOOM_H
