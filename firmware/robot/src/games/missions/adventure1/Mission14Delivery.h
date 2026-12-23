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
//   ★★  once per delivery, at DELIVERY_CUE_MM, ELXIE plays the Happy lights. Coming to rest within
//       DELIVERY_CUE_RESPONSE_MS is a cue stop: the delivery and its travel estimate go on. The star
//       is earned when the child then drives on and delivers. A cue stop already inside the window
//       that is not left within DELIVERY_CUE_RESUME_MS is judged as the delivery, without this star.
//   ★★★ that delivery also ended with a gentle stop: from 80 % of the cruise output (peak in the
//       last DELIVERY_CRUISE_WINDOW_MS) to rest no faster than DELIVERY_GENTLE_MAX_DECEL output/s. Only the last
//       stretch of driving counts, never the cue stop before it.
class Mission14Delivery : public Mission
{
public:
    static constexpr uint8_t EVIDENCE_BASE = OBJECTIVE_COMPLETION;
    static constexpr uint8_t EVIDENCE_CUE = OBJECTIVE_ANOTHER;
    static constexpr uint8_t EVIDENCE_GENTLE = OBJECTIVE_BONUS;
    static constexpr uint8_t HINT_DELIVER = 0; // HINT_NUDGE / HINT_EXAMPLE arg: drive a bit, then stop

    MissionId id() const override { return MissionId::M1_4; }
    void begin(Ms now, uint32_t seed, uint16_t saved) override;
    MissionStep step(Ms now, const Observation &obs) override;

    // Pure helpers, public for the tests.
    static int32_t distanceMm(int64_t outputMs); // output * ms -> mm at the assumed full speed

private:
    static constexpr uint8_t RING = 128;
    struct Sample { Ms t; int16_t avg; };
    void push(Ms now, int16_t avg);
    static bool inWindow(const Sample &s, Ms restStart);
    bool gentle(Ms restStart) const;
    int32_t travelMm() const { return acc_ > 0 ? distanceMm(acc_) : 0; }
    void stopped(Ms now, MissionStep &out);                             // a stretch of driving ended
    void judge(int32_t mm, bool soft, bool cueStop, MissionStep &out); // the delivery ended
    void progress(Ms now) { lastProgress_ = now; hintLevel_ = 0; }

    Sample ring_[RING];
    uint8_t head_ = 0, count_ = 0;
    bool inDrive_ = false;
    int64_t acc_ = 0;        // output * ms, signed (forward positive), this delivery
    enum class Cue : uint8_t { WAITING, OPEN, STOPPED };
    Cue cue_ = Cue::WAITING; // this delivery's Happy lights
    Ms cueAt_ = 0;
    bool paused_ = false;    // at a cue stop: the next drive carries this delivery on
    bool pausedSoft_ = false;
    Ms pausedAt_ = 0;
    int32_t stretchMm_ = 0;  // travel when this stretch of driving began
    Ms lastT_ = 0;
    Ms stillSince_ = 0;      // 0 = the wheels are not at rest
    Ms lastProgress_ = 0;
    uint8_t hintLevel_ = 0;
};
} // namespace mission

#endif // MISSION_14_DELIVERY_H
