#ifndef MISSION_13_PARK_H
#define MISSION_13_PARK_H

#include "../Mission.h"
#include "../MotionClassifier.h"

namespace mission
{
// Mission 1.3 Park in the Garage (Game Guide): drive gently into the garage and stop without
// bumping the back wall. Judged on the front distance sensor, the wheel output the gate accepted
// and the IMU bump.
//
//   A clean park: the child drove forward (ACTION_HOLD_MS), then the wheels were at rest for
//   PARK_HOLD_MS with the wall reading PARK_NEAR_CM..PARK_FAR_CM, and no bump since the robot was
//   last out of the garage (wall >= PARK_LEAVE_CM for PARK_LEAVE_HOLD_MS). A bump is forward
//   driving (>= PARK_BUMP_SETTLE_MS) with the wall near; it spoils this park, kindly, until the
//   robot backs out.
//   ★   one clean park.
//   ★★  a clean park reached with PARK_CREEP_PUSHES separate forward pushes on that approach. A push
//       starts within PARK_CREEP_NEAR_CM of the wall but outside the zone, after the wheels rested
//       PARK_PUSH_RELEASE_MS, and lasts PARK_PUSH_MIN_MS. Holding the stick is one push.
//   ★★★ a second clean park after driving out. After the first park the child has
//       PARK_LEAVE_WAIT_MS to start driving out, then PARK_SECOND_WAIT_MS to park again; if either
//       runs out the attempt ends with what the first park earned.
class Mission13Park : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_CREEP = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_TWICE = OBJECTIVE_BONUS;
    static constexpr uint8_t HINT_DRIVE_IN = 0; // HINT_NUDGE / HINT_EXAMPLE arg
    static constexpr uint8_t HINT_BACK_UP = 1;  // too close to the wall

    MissionId id() const override { return MissionId::M1_3; }
    uint8_t obstacleStopCm() const override;
    uint8_t obstacleClearCm() const override;
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

private:
    enum class Stage : uint8_t { FIRST, WAIT_LEAVE, WAIT_SECOND };
    void trackPush(Ms now, bool fwd, bool rest);
    void progress(Ms now) { lastProgress_ = now; hintLevel_ = 0; }

    Stage stage_ = Stage::FIRST;
    uint8_t parks_ = 0;
    bool drove_ = false;     // drove forward since the robot was last out of the garage
    bool spoiled_ = false;   // bumped since then
    bool pushing_ = false;   // a push is under way until the stick is released
    bool pushNear_ = false;  // it started near the wall and has not been counted yet
    Ms pushSince_ = 0;
    Ms restSince_ = 0;       // 0 = not at rest
    uint8_t pushes_ = 0;     // counted on this approach
    bool crept_ = false;     // a clean park was reached with enough of them
    int16_t lastCm_ = 0;     // last valid distance reading (0 = none yet)
    Ms fwdSince_ = 0;        // 0 = not driving forward now
    Ms holdSince_ = 0;       // 0 = park conditions not holding
    Ms lastValid_ = 0;       // last valid distance reading
    Ms awaySince_ = 0;       // wall read far since (0 = not now)
    Ms closeSince_ = 0;      // stopped too close since (0 = no)
    bool closeSaid_ = false;
    Ms deadline_ = 0;
    Ms lastProgress_ = 0;
    uint8_t hintLevel_ = 0;
};
} // namespace mission

#endif // MISSION_13_PARK_H
