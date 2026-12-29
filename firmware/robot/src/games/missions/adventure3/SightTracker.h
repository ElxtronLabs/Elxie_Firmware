#ifndef SIGHT_TRACKER_H
#define SIGHT_TRACKER_H

#include "../MissionTypes.h"
#include "Adventure3Config.h"

namespace mission
{
// Follows one "something in front" at a time, from the front distance and ELXIE's own wheels
// (Adventure 3: ELXIE drives itself and must stop when it sees something).
//
//   seen     something came within SEE_CM (wasMoving: ELXIE was driving just before)
//   stopped  the wheels came to rest after it was seen (or ELXIE was already still)
//   moved    the wheels moved again while it was still there
//   gone     it was farther than SEE_CLEAR_CM (or no echo) for SEE_CLEAR_HOLD_MS
// Only while obs.selfDriving: otherwise the sighting is dropped without a "gone".
class SightTracker
{
public:
    struct Update
    {
        bool seen = false;
        bool stopped = false;
        bool moved = false;
        bool gone = false;
    };

    void reset();
    Update update(Ms now, const Observation &obs);

    bool inSight() const { return inSight_; }
    bool wasMoving() const { return wasMoving_; }          // driving when it was seen
    bool wasBackward() const { return wasMoving_ && backward_; } // ... and rolling backward
    int16_t firstCm() const { return firstCm_; }           // distance when first seen
    bool late() const { return firstCm_ < cfg::SEE_LATE_CM; }   // it came in too close to stop for
    bool stoppedInTime() const { return stopped_ && stopMs_ <= cfg::SEE_FREEZE_MS; }
    bool moved() const { return moved_; }
    Ms heldMs() const { return heldMs_; }                  // how long it was there (valid at gone)

private:
    bool inSight_ = false;
    bool wasMoving_ = false;
    bool stopped_ = false;
    bool moved_ = false;
    bool farPending_ = false;
    bool everMoved_ = false;
    bool lastBackward_ = false; // the way the wheels last turned
    bool backward_ = false;     // ... when it was seen
    int16_t firstCm_ = 0;
    Ms seenAt_ = 0;
    Ms stopMs_ = 0;
    Ms farSince_ = 0;
    Ms heldMs_ = 0;
    Ms lastMovingAt_ = 0;
};
} // namespace mission

#endif // SIGHT_TRACKER_H
