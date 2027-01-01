// Road following with corners and junctions (Adventure 4): pure logic, no hardware, so it is
// tested on the PC (test_host/road). Motion feeds it the 8 line sensors, the gyro heading and the
// wheels' real output every control tick, and drives the wheels at what it returns.
//
// ELXIE keeps the tape under the middle sensors, each wheel faster or slower by how far it is off. The tape
// slipped off one end of the bar: turn on the spot to that side. Until a branch appears: ROAD_BRANCH_SENSORS or more sensors on
// black, out to the end of the bar. It then drives straight over it and looks what is left:
//   the road goes on ahead (side road, crossroads, the bar of a T)  -> straight on
//   nothing ahead, branch on one side (a corner)                    -> turn to that side
//   nothing ahead, branch on both sides (the end of a T)            -> turn ROAD_T_LEFT ? left : right,
//                                                                      then the other way if no road is there
//   nothing ahead and no branch before it (a gap, a dead end)       -> no turn: the caller sees "no line"
// A turn: roll until the wheels are over the corner, pause, turn on the spot until ELXIE is about
// parallel to the new road and the sensors see it. If it slips away while stopping, turn back a
// little. No road within ROAD_TURN_MAX_DEG: LOST.
// The finish pad (black that stays) is the caller's to judge, see road_runner.
#pragma once
#include <stdint.h>

#include "blocks_config.h"

namespace road {

enum class Phase : uint8_t { TRACK, BRANCH, LOOK, ROLL, PAUSE, TURN, SETTLE, BACK, LOST };
enum class Choice : uint8_t { NONE, STRAIGHT, LEFT, RIGHT, T_LEFT, T_RIGHT };
const char* choiceName(Choice c);

// ANY: every road, bends of any angle and the junctions above. CIRCLE: 4.2, 4.5, 4.6, no corners or junctions
// looked for: the only other tape is a start line across it, perhaps at a slant (LineCounter).
enum class Mode : uint8_t { ANY, CIRCLE };

// What the line sensors (0 = white .. 100 = black) say about the road. The floor is never road,
// even where it reads a little dark.
struct View {
  uint8_t black = 0;   // bit i = sensor i on black
  uint8_t clear = 0;   // bit i = sensor i on clearly black (ROAD_CLEAR_BLACK)
  float position = 0;  // -100 (left) .. +100 (right), valid when seen
  bool seen = false;
};
// The faint edges of the tape count for the position, but alone they are no road.
View look(const uint8_t line[8]);

// 4.5 / 4.6: how sharply a circle bends, and what that means for the speeds 1 slow, 2 medium, 3 fast.
enum class Curve : uint8_t { TIGHT, MEDIUM, EASY };
Curve curveOf(float radiusMm);
const char* curveName(Curve c);
bool curveHolds(Curve c, uint8_t speed);        // ELXIE stays on this curve at this speed
uint8_t curveSpeedPct(Curve c, uint8_t speed);  // %

// Counts the curves of a road (4.3, 4.7) from the heading: a turn of minDeg or more that ends in a straight or in a turn
// the other way. Two bends the same way with no straight between them are one curve.
class CurveCounter {
 public:
  void start(float yaw, float minDeg);
  void update(float yaw, uint32_t dtMs);
  void finish(float yaw) { close(yaw); }  // the run ended: the last curve counts too
  uint8_t count() const { return count_; }

 private:
  void close(float at);
  float min_ = 0, from_ = 0, far_ = 0;  // heading where this turn began; the farthest it got
  int8_t dir_ = 0;                       // turning left +1, right -1, not known yet 0
  float past_[3] = {};                   // heading 1, 2 and 3 thirds of ROAD_STRAIGHT_MS ago
  uint8_t pastN_ = 0;
  uint32_t ms_ = 0;
  uint8_t count_ = 0;
};

// On a circle: where the tape nearest to `last` is (-100 .. +100), whatever else is under the bar.
float tapeNear(const uint8_t line[8], float last);

// More black under the bar than the road alone: a strip of tape across it. Wide, or beside the road (at a slant).
bool strip(uint8_t black);

// The start line of a circle (4.2, 4.5, 4.6). ELXIE may cross it at a slant: then the strip sweeps over the bar from one
// end to the other and is never under most sensors at once.
class LineCounter {
 public:
  void start() { *this = LineCounter(); }
  bool update(uint8_t black, uint32_t dtMs);  // true once per crossing, when it is behind the bar
  float mmPerS() const { return mmPerS_; }    // speed over the last one, 0 = not measured
  float slantDeg() const { return slant_; }   // of the last one, if the speed was measured
  bool crossing() const { return open_ && ticks_ >= ROAD_LINE_TICKS && t_ - last_ < ROAD_LINE_GAP_MS; }  // over a strip now
  uint32_t crossMs() const { return last_ - from_; }
  uint8_t sensors() const;                    // how many the last strip went over

 private:
  bool close();
  void measure();
  uint32_t t_ = 0, from_ = 0, last_ = 0, full_ = 0;
  uint32_t on_[8] = {}, off_[8] = {};  // when each sensor last came onto black, and off it
  uint8_t was_ = 0, seen_ = 0, ticks_ = 0;
  bool open_ = false;
  float mmPerS_ = 0, slant_ = 0;
};

struct Input {
  uint8_t clear = 0;       // View::clear
  uint8_t black = 0;       // bit i = line sensor i on black (0 = left end of the bar)
  float position = 0;      // -100 (left) .. +100 (right)
  float yaw = 0;           // degrees, positive = left
  const uint8_t* line = nullptr;  // the 8 sensors themselves (0..100): on a circle, to tell the road from a strip beside it
  bool seen = true;        // the road is under the bar
  bool yawOk = false;      // gyro there; without it a turn is limited by time only
  float outLeft = 0, outRight = 0;  // what the wheels got last tick, %
  uint32_t dtMs = 0;
};
struct Output {
  float left = 0, right = 0;  // %
};

// How the steering follows the tape, in % of wheel power (one wheel gets it more, the other less):
struct Pid {
  float p = ROAD_PID_P;  // how hard, by how far the tape is off the middle
  float i = ROAD_PID_I;  // more and more while it stays off (a long bend)
  float d = ROAD_PID_D;  // against its movement: starts early, and brakes before the middle
};

class Follower {
 public:
  // mmPerS: how fast ELXIE goes at speedPct.
  void start(float speedPct, float mmPerS, Mode mode = Mode::ANY);
  Output update(const Input& in);
  void setPid(const Pid& pid) { pid_ = pid; }  // after start()
  void setBreaks(bool on) { breaks_ = on; }       // after start(): 4.4, the road may be broken
  void setKick(float pct) { kick_ = pct; }        // after start()
  // after start(): too fast for this curve. Roll in at ROAD_SPEED_SLOW, then full speed with at most this much steering (%).
  void setLeave(float steerMax) { leaving_ = true; steerMax_ = steerMax; }
  void setCornerMm(float mm) { cornerMm_ = mm; }  // after start()
  Phase phase() const { return phase_; }
  bool searching() const { return searching_; }  // turning to where the tape went
  bool lost() const { return phase_ == Phase::LOST; }
  // Between the branch and the new road: seeing no line (or a wide one) is expected here.
  bool turning() const { return phase_ >= Phase::ROLL && phase_ <= Phase::BACK; }
  float mmPerS() const { return mmPerS_; }  // measured on the tapes crossed so far
  bool searchedOut() const { return searchedOut_; }  // LOST because looking to the side found nothing
  uint8_t pushes() const { return pushes_; }  // stuck on a circle and pushed on
  bool stuck() const { return stuck_; }  // LOST because the wheels could not turn ELXIE
  Choice lastChoice() const { return choice_; }
  float turnedDeg() const { return turned_; }   // the last turn, + = the way it chose
  uint8_t choices() const { return choices_; }  // counts up with every branch decided

 private:
  void enter(Phase p) { phase_ = p; phaseMs_ = 0; }
  void decide(Choice c) { choice_ = c; ++choices_; }
  void beginTurn(const Input& in);
  Output centre(const Input& in);
  void overStrip(const Input& in);
  uint32_t slowMs(uint32_t ms) const { return speed_ > ROAD_SPEED_SLOW ? (uint32_t)(ms * ROAD_SPEED_SLOW / speed_) : ms; }  // a time at Slow
  Output spin(const Input& in, int8_t dir, float base);
  Phase phase_ = Phase::TRACK;
  Choice choice_ = Choice::NONE;
  uint8_t pushes_ = 0;
  uint8_t choices_ = 0;
  Mode mode_ = Mode::ANY;
  bool searching_ = false, searchedOut_ = false, breaks_ = false;
  float searchYaw_ = 0;  // heading when the search began
  float branchSide_ = 0;  // the last branch passed was on this side (-100 left, 100 right, 0 none or both)
  Pid pid_;
  float cornerMm_ = ROAD_CORNER_MM;
  float kick_ = ROAD_KICK_PCT;
  bool leaving_ = false;
  float steerMax_ = 0;
  uint32_t rollInMs_ = 0;
  uint32_t kickMs_ = 0;  // since ELXIE set off
  float odo_ = 0, on_[8] = {};  // mm driven; where each sensor last came onto black
  uint8_t was_ = 0;
  bool square_ = false;  // this corner is square, not a bend
  float rollTo_ = 0;     // ROLL ends when mm_ gets here
  uint8_t rolls_ = 0;    // rolled on in the middle of this turn
  uint8_t backs_ = 0;    // turned back for the road, this corner
  float sum_ = 0, slow_ = 0;  // I: the error added up; D: the error, a little behind
  bool pidOn_ = false;
  float lastPos_ = 0;   // where the tape was last seen
  uint32_t stripMs_ = 0;  // CIRCLE: over a strip across the road this long
  bool hold_ = false;     // ... and steering as on average before it:
  float avg_ = 0;         // that steering, %
  float turn_ = 0;        // CIRCLE: the steady steering this circle needs, %, learned on the way
  uint32_t runMs_ = 0;    // CIRCLE: since the start
  uint32_t stallMs_ = 0;  // stuck? since stallYaw_
  float stallYaw_ = 0, stallKick_ = 0;
  float heldPos_ = 0;     // where the black was meanwhile
  int8_t stripFrom_ = 0;  // the strip came onto the bar at this end: -1 left, +1 right, 0 both or none
  bool merged_ = false;   // it has reached the road: from now on the road is the tape on that side
  uint32_t clearMs_ = ROAD_LINE_LONG_AGO;  // since the strip was last seen
  float speed_ = 0, mmPerS_ = 0;
  float mm_ = 0;        // driven since the branch's leading edge
  float lookMm_ = 0;    // driven since the branch was behind the bar
  uint32_t phaseMs_ = 0;
  bool left_ = false, right_ = false;  // branches seen
  uint8_t ends_ = 0;    // the ends of the bar that were on clearly black there (bits 0 and 7)
  uint8_t ahead_ = 0;   // readings in a row with road ahead
  uint8_t clear_ = 0;   // readings in a row without a branch
  int8_t sign_ = 1;     // turn direction, +1 = left
  bool second_ = false; // T: the other way
  float yaw0_ = 0;      // heading when the first turn began
  float boost_ = 0;     // extra turn power while the wheels don't get ELXIE round
  float checkYaw_ = 0, sideYaw_ = 0;  // heading at the last power check / when this way began
  uint32_t checkMs_ = 0;
  bool stuck_ = false;
  float guess_ = 0;       // mmPerS_ at the start
  float bandEffMs_ = 0;   // time over the branch, weighted by the wheels' real output
  uint8_t bandMax_ = 0;   // most sensors on black there
  float turned_ = 0;
  float trackMm_ = 1e6f;  // driven since the last turn
};

}  // namespace road
