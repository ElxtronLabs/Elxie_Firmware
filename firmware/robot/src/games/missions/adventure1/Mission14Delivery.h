#ifndef MISSION_14_DELIVERY_H
#define MISSION_14_DELIVERY_H

#include "../Mission.h"
#include "../MotionClassifier.h"

namespace mission
{
// Mission 1.4 Special Delivery, the Adventure 1 checkride (Game Guide): a light cup sits on
// ELXIE's back; drive to a target and stop; a hard stop slides the cup.
//
//   A delivery is one drive from rest to rest (rest confirmed after STOP_HOLD_MS). Its distance is
//   dead-reckoned from the wheel output the gate accepted (no encoder is read), so it is a travel
//   estimate, not a measurement. A drive shorter than DELIVERY_MIN_DRIVE_MM is a tap and is ignored.
//   In the window (target +- tolerance) it is delivered; outside it, ELXIE says so kindly and the
//   child drives again: no game over.
//   ★   a delivery in the window.
//   ★★  not defined yet (open item), never awarded.
//   ★★★ that delivery also ended with a gentle stop: from 80 % of the cruise output (peak in the
//       last DELIVERY_CRUISE_WINDOW_MS) to rest no faster than DELIVERY_GENTLE_MAX_DECEL output/s.
// Evidence bits: BASE, GENTLE.
class Mission14Delivery : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = 1;
    static constexpr uint8_t EVIDENCE_GENTLE = 4;
    static constexpr uint8_t HINT_DELIVER = 0; // HINT_NUDGE / HINT_EXAMPLE arg: drive a bit, then stop

    MissionId id() const override { return MissionId::M1_4; }
    void begin(Ms now, uint32_t seed) override;
    MissionStep step(Ms now, const Observation &obs) override;

    // Pure helpers, public for the tests.
    static int32_t distanceMm(int64_t outputMs); // output * ms -> mm at the assumed full speed

private:
    static constexpr uint8_t RING = 128;
    struct Sample { Ms t; int16_t avg; };
    void push(Ms now, int16_t avg);
    static bool inWindow(const Sample &s, Ms restStart);
    bool gentle(Ms restStart) const;
    void progress(Ms now) { lastProgress_ = now; hintLevel_ = 0; }

    Sample ring_[RING];
    uint8_t head_ = 0, count_ = 0;
    bool inDrive_ = false;
    int64_t acc_ = 0;        // output * ms, signed (forward positive), this drive
    Ms lastT_ = 0;
    Ms stillSince_ = 0;      // 0 = the wheels are not at rest
    Ms lastProgress_ = 0;
    uint8_t hintLevel_ = 0;
};
} // namespace mission

#endif // MISSION_14_DELIVERY_H
