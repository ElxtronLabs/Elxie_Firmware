// Motion service: timed drives with gyro heading-hold, gyro turns, continuous
// drive, tank drive. Owns the cliff guard, speed cap and acceleration ramp.
// Every new command supersedes the previous one (new job token), which also
// releases any script that was waiting on the old job.
#pragma once
#include <stdint.h>

#include "grid_step.h"
#include "road_follow.h"
#include "road_surface.h"

class Motion {
 public:
  void begin();
  uint32_t driveTimed(bool forward, float speed, float secs);
  uint32_t turn(bool left, float degrees);
  void drive(bool forward, float speed);
  void setMotors(float left, float right);
  uint32_t spin(bool left, float secs);
  uint32_t arc(bool left, float speed, float secs);
  uint32_t moveUntil(bool forward, float speed, uint8_t until);  // 1 obstacle, 2 line, 3 edge
  uint32_t followLine(float speed, float secs, float kick = 0);    // secs 0 = until a junction; kick: % for the first ROAD_KICK_MS
  // Follow a road round corners and over junctions (Adventure 4): see road_follow.h
  uint32_t followRoad(float speed, float secs, float mmPerS, road::Mode mode);
  const road::Follower& roadState() const { return road_; }
  void setRoadBreaks(bool on) { road_.setBreaks(on); }
  void setRoadLeave(float steerMax) { road_.setLeave(steerMax); }  // too fast for this curve (4.5, 4.6)
  void setRoadKick(float pct) { road_.setKick(pct); }
  void setRoadCorner(float mm) { road_.setCornerMm(mm); }
  void setRoadPid(const road::Pid& pid) { road_.setPid(pid); }  // after followRoad()
  // Turn a little left and right over the road, to learn the table and the tape (Adventure 4). Needs the gyro.
  uint32_t surfaceCheck();
  road::SurfaceCheck& surfaceState() { return surface_; }
  uint32_t joystickDrive(float secs);                              // secs 0 = until stopped
  // One grid square forward (or the speed calibration run), lines + calibrated speed: see grid_step.h
  uint32_t gridStep(float mmPerS, float trimMm, bool calibrate, uint8_t speedPct);
  const grid::Step& gridState() const { return grid_; }
  void setBrakeOnStop(bool brake) { brakeOnStop_ = brake; }
  void stop();
  void emergencyStop();
  bool done(uint32_t token) const { return token != token_ || mode_ == IDLE || mode_ == CONTINUOUS; }
  bool lastStopWasCondition() const { return untilMet_; }
  void update(uint32_t dtMs);
  bool guardActive() const { return guardActive_; }
  float outLeft() const { return outL_; }
  float outRight() const { return outR_; }

 private:
  enum Mode : uint8_t { IDLE, TIMED, TURN, CONTINUOUS, SPIN, ARC, UNTIL, FOLLOW, JOYSTICK, GRID, ROAD, SURFACE };
  uint32_t newJob(Mode m);
  Mode mode_ = IDLE;
  uint32_t token_ = 0;
  uint32_t endMs_ = 0;
  float speed_ = 0, cmdL_ = 0, cmdR_ = 0, outL_ = 0, outR_ = 0;
  float startYaw_ = 0, targetYaw_ = 0;
  int8_t turnSign_ = 1;
  bool guardActive_ = false;
  uint32_t brakeUntil_ = 0;
  bool brakeOnStop_ = true;
  bool timed_ = false;     // endMs_ applies (SPIN/ARC/FOLLOW/JOYSTICK)
  uint8_t until_ = 0;
  bool untilMet_ = false;
  bool arcLeft_ = false;
  grid::Step grid_;
  road::Follower road_;
  road::SurfaceCheck surface_;
  float kick_ = 0, followPos_ = 0;  // FOLLOW
  uint32_t kickEnd_ = 0;
  float roadPos_ = 0;  // where the road was last seen
};

extern Motion motion;
