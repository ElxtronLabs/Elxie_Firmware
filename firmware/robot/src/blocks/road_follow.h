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

#include "road_turn.h"

namespace road {

enum class Phase : uint8_t { TRACK, BRANCH, LOOK, ROLL, PAUSE, TURN, SETTLE, BACK, LOST };
enum class Choice : uint8_t { NONE, STRAIGHT, LEFT, RIGHT, T_LEFT, T_RIGHT };
const char* choiceName(Choice c);

// ANY: every road, bends of any angle and the junctions above. CIRCLE: 4.2, no corners or junctions looked for.
enum class Mode : uint8_t { ANY, CIRCLE };

// What the line sensors (0 = white .. 100 = black) say about the road. The floor is never road,
// even where it reads a little dark.
struct View {
  uint8_t black = 0;   // bit i = sensor i on black
  float position = 0;  // -100 (left) .. +100 (right), valid when seen
  bool seen = false;
};
// The faint edges of the tape count for the position, but alone they are no road.
View look(const uint8_t line[8]);

struct Input {
  uint8_t black = 0;       // bit i = line sensor i on black (0 = left end of the bar)
  float position = 0;      // -100 (left) .. +100 (right)
  float yaw = 0;           // degrees, positive = left
  bool seen = true;        // the road is under the bar
  bool yawOk = false;      // gyro there; without it a turn is limited by time only
  float outLeft = 0, outRight = 0;  // what the wheels got last tick, %
  uint32_t dtMs = 0;
};
class Follower {
 public:
  // mmPerS: how fast ELXIE goes at speedPct.
  void start(float speedPct, float mmPerS, Mode mode = Mode::ANY);
  Output update(const Input& in);
  Phase phase() const { return phase_; }
  bool driving() const { return phase_ <= Phase::ROLL && !searching_; }  // along the road, not a pause or a turn
  bool searching() const { return searching_; }  // turning to where the tape went
  bool lost() const { return phase_ == Phase::LOST; }
  // Between the branch and the new road: seeing no line (or a wide one) is expected here.
  bool turning() const { return phase_ >= Phase::ROLL && phase_ <= Phase::BACK; }
  float mmPerS() const { return mmPerS_; }  // measured on the tapes crossed so far
  bool walking() const { return turner_.walking(); }
  void setWalking(bool w) { turner_.setWalking(w); }  // the surface check already had to
  float cruise() const { return cruise_; }
  float mmPerSNow() const { return mmPerS_ * cruise_; }  // faster on a straight road
  float learnedMm() const { return learned_; }
  bool stuck() const { return stuck_; }  // LOST because the wheels could not turn ELXIE
  Choice lastChoice() const { return choice_; }
  float turnedDeg() const { return turned_; }   // the last turn, + = the way it chose
  uint8_t choices() const { return choices_; }  // counts up with every branch decided

 private:
  void enter(Phase p) { phase_ = p; phaseMs_ = 0; }
  void decide(Choice c) { choice_ = c; ++choices_; }
  void beginTurn(const Input& in);
  Output centre(const Input& in);
  Output spin(const Input& in, int8_t dir);
  Phase phase_ = Phase::TRACK;
  Choice choice_ = Choice::NONE;
  uint8_t choices_ = 0;
  Mode mode_ = Mode::ANY;
  bool searching_ = false;
  float branchSide_ = 0;  // the last branch passed was on this side (-100 left, 100 right, 0 none or both)
  float yaws_[6] = {}, bend_ = 0;  // recent headings; how fast the road itself turns (deg/s, slow average)
  bool yawsSet_ = false;
  bool turnSide_ = false;  // branchSide_ is the way of the last turn: the tape seen leaving at an end tells more
  float lastPos_ = 0;   // where the tape was last seen
  float speed_ = 0, mmPerS_ = 0;
  float mm_ = 0;        // driven since the branch's leading edge
  float lookMm_ = 0;    // driven since the branch was behind the bar
  uint32_t phaseMs_ = 0;
  bool left_ = false, right_ = false;  // branches seen
  uint8_t ahead_ = 0;   // readings in a row with road ahead
  uint8_t clear_ = 0;   // readings in a row without a branch
  int8_t sign_ = 1;     // turn direction, +1 = left
  bool second_ = false; // T: the other way
  float yaw0_ = 0;      // heading when the first turn began
  Turner turner_;
  float odo_ = 0, on_[8] = {};  // mm driven; where each sensor last came onto black
  uint8_t was_ = 0;
  float cruise_ = 1;     // times speed_ now
  uint32_t straightMs_ = 0;
  float learned_ = 0;    // mm to roll more (+) or less before a corner, kept from run to run
  float rollTo_ = 0;     // ROLL ends when mm_ gets here
  uint8_t rolls_ = 0;    // rolled on in the middle of this turn
  bool square_ = false;  // this corner is square, not a bend
  uint8_t backs_ = 0;   // turned back for a road that slipped away, this corner
  float sideYaw_ = 0;   // heading when this way began
  bool stuck_ = false;
  float guess_ = 0;       // mmPerS_ at the start
  float bandEffMs_ = 0;   // time over the branch, weighted by the wheels' real output
  uint8_t bandMax_ = 0;   // most sensors on black there
  float turned_ = 0;
  float trackMm_ = 1e6f;  // driven since the last turn
};

}  // namespace road
