#include "road_runner.h"

#include <math.h>
#include <stdio.h>

#include "../games/missions/MissionRunner.h"
#include "../games/missions/adventure4/Adventure4Config.h"
#include "blocks_config.h"
#include "face.h"
#include "grid.h"
#include "lights.h"
#include "motion.h"
#include "platform.h"
#include "remote_link.h"
#include "sensor_hub.h"
#include "sound.h"
#include "vm/opcodes_gen.h"

namespace roadrun {

namespace en = elx::enums;
namespace mcfg = mission::cfg;
using mission::FeedbackKind;
using mission::MissionId;
using mission::MissionRunner;
using mission::Phase;
using mission::RoadEnd;
using mission::RoadEvent;

// ---- the seven missions
struct Info {
  const char* id;
  const char* title;
  const char* goal;
};
static const Info kInfo[7] = {
    {"4.1", "Follow the Line", "follow, then lift me"},
    {"4.2", "Round and Round", "one lap of the circle"},
    {"4.3", "Build a Road", "tape road to a pad"},
    {"4.4", "Road Repair", "lost? fix the road"},
    {"4.5", "Too Fast!", "big circle, 3 speeds"},
    {"4.6", "Twisty Turn", "small circle, speeds"},
    {"4.7", "My Road Trip", "your road to the pad"},
};
static const char* const kSpeedName[4] = {"-", "Slow", "Medium", "Fast"};

enum State : uint8_t { OFF, NOTICE, PREP, READY, CHECK, RUN, AFTER, ASK, DONE };
static State g_state = OFF;
static bool g_leave = false, g_leaving = false, g_ready = false;
static MissionRunner g_runner;
static bool g_blocked = false;  // 4.1 / 4.7: a hand stopped the last run and it counts: a pat goes on
static uint8_t g_index = 0;  // 0..6 = 4.1..4.7
static uint8_t g_speed = 1;  // 1 slow .. 3 fast

static bool pickSpeed() { return g_index == 4 || g_index == 5; }

// 4.5 / 4.6: the first pat drives one lap at Slow that measures the circle; the three speeds are set from it. It is no
// run for the mission. Kept until the mission ends, or the joystick is pushed up or down (another circle).
static bool g_curveKnown = false, g_learning = false;
static bool g_curveAsk = false;  // learned, and the child has not said yes yet: without wheel encoders it is only a guess
static float g_radiusMm = ROAD_CURVE_GUESS_MM;
static bool g_learnFrom = false;  // the measured lap has begun
static float g_learnYaw = 0, g_learnMmps = 0;
static uint32_t g_learnAt = 0;
static uint8_t g_learnLines = 0;  // start line crossings that measured the speed
static bool g_learnEnd = false;  // put down just past the line, and now over it: round, near enough
static bool g_learnLined = false, g_learnRound = false;  // the measured lap began at the start line; it is back there
static bool mustLearn() { return pickSpeed() && !g_curveKnown && sensors.state().imuOk; }
static road::Curve curve() { return road::curveOf(g_radiusMm); }

// ---- events for the mission: a few may come in one tick (END, then ANSWER); one per step goes out
static RoadEvent g_fifo[4];
static uint8_t g_fifoN = 0;
static bool queue(const RoadEvent& e) {
  if (g_fifoN >= 4) return false;
  g_fifo[g_fifoN++] = e;
  return true;
}
static bool queueKind(RoadEvent::Kind k, bool yes = false) {
  RoadEvent e;
  e.kind = k;
  e.yes = yes;
  return queue(e);
}

// ---- input (fresh presses only)
static bool g_prevTouch = true, g_ignoreTouch = true, g_prevA = true, g_prevB = true, g_joyLatch = true;
static bool g_prevRemote = false;
static bool g_runHadRemote = false;
static uint32_t g_abMs = 0, g_liftMs = 0;
static void resetInput() {
  g_prevTouch = g_ignoreTouch = sensors.state().touch[0];
  g_prevRemote = remote.connected();
  g_prevA = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  g_prevB = remote.button(REMOTE_BTN_B);
  g_joyLatch = true;
}

// ---- screens
static char g_status[24] = "";
static uint32_t g_until = 0;
static bool g_overlay = false;
static bool g_lastSeen = false;  // READY: the line under ELXIE (redraw on change)

static bool handInFront() { return sensors.state().distanceCm <= ROAD_SAFETY_CM; }

// The road under ELXIE; a floor that reads a little dark is no road.
static bool roadSeen() { return road::look(sensors.state().line).seen; }

// For the Ready screen: until the surface check has run, this table is unknown, so do not send the child away.
static bool roadLikely() { return roadSeen() || (sensors.state().imuOk && !sensors.surfaceKnown()); }

static void drawBase() {
  char big[24], small[32];
  switch (g_state) {
    case READY:
      if (mustLearn()) {
        face.message(roadLikely() ? "Pat to go" : "Put me on", roadLikely() ? "I learn the circle" : "the road");
      } else if (g_curveAsk) {
        snprintf(big, sizeof big, "%s?", road::curveName(curve()));
        face.message(big, "pat: yes, < >: change");
      } else if (pickSpeed()) {
        snprintf(big, sizeof big, "< %s >", kSpeedName[g_speed]);
        face.message(big, roadLikely() ? "pat to go" : "put me on the road");
      } else {
        const char* go = !g_blocked ? "Pat to go" : g_index == 6 ? "Pat to pay" : "Pat: go on";
        const char* goal = !g_blocked ? kInfo[g_index].goal : g_index == 6 ? "then I drive on" : "5 more seconds";
        face.message(roadLikely() ? go : "Put me on", roadLikely() ? goal : "the road");
      }
      break;
    case RUN:
      if (g_learning) {
        face.message("Learning...", "once round");
        break;
      }
      snprintf(small, sizeof small, "%s%s%s", pickSpeed() ? kSpeedName[g_speed] : "", pickSpeed() ? "  " : "", "B: stop");
      face.message(g_status[0] ? g_status : "Following...", small);
      break;
    default:
      break;
  }
}

static void flash(const char* big, const char* small, uint8_t fx, uint32_t ms) {
  face.message(big, small);
  if (fx) sound.playEffect(fx);
  g_until = millis() + ms;
  g_overlay = true;
}

static void notice(const char* big, const char* small, uint32_t ms) {  // then back to the menu
  motion.stop();
  lights.off();
  face.message(big, small);
  g_state = NOTICE;
  g_until = millis() + ms;
}

static void toReady() {
  motion.stop();
  lights.off();
  g_overlay = false;
  g_state = READY;
  g_lastSeen = roadLikely();
  drawBase();
}

// ---- a run
static uint32_t g_runStart = 0, g_lostSince = 0, g_padSince = 0, g_padLast = 0;
static bool g_lostPending = false, g_padPending = false;
static float g_yaw0 = 0;
static road::CurveCounter g_counter;
static uint8_t g_curves = 0;
static uint32_t g_followToken = 0;
static uint8_t g_choices = 0;  // branches reported so far (serial)
static bool g_wasTurning = false;
static uint32_t g_traceAt = 0;
static uint8_t g_faint = 0;    // darkest reading that was not black (floor, covered lines), serial, for tuning
static uint16_t g_padSeenMm = 0;  // the longest black under ROAD_PAD_SENSORS sensors in this run, and under 4 or more:
static uint8_t g_padSeenMax = 0;   // its most sensors (shown in test builds when a run misses the pad)
static uint8_t g_marks = 0;  // start line crossings in this run
static road::LineCounter g_line;
static bool g_tooFast = false;  // this run is made to leave the circle
static uint8_t g_pushes = 0, g_holdStill = 0;
static float g_lineYaw = 0;  // heading at the last one
static uint32_t g_padMs = 0;   // black this long under most sensors = the pad (or no road at all)
static uint32_t g_bandSince = 0;  // the black band being crossed (serial, for tuning)
static uint8_t g_bandMax = 0;     // its most sensors, 0 = none

// Any track; a circle (4.2, 4.5, 4.6) has no corners to look for.
static road::Mode roadMode() { return g_index == 1 || pickSpeed() ? road::Mode::CIRCLE : road::Mode::ANY; }
static bool hasPad() { return g_index == 2 || g_index == 3 || g_index == 6; }  // 4.3, 4.4, 4.7 end on a finish pad

// Fixed values, no adjustment to the surface, the battery or the robot. Test builds only: before a run the joystick
// picks one of them (up / down) and changes it (left / right) until ELXIE is switched off, to find the right
// ROAD_TABLE_SPEED and ROAD_PID_* without flashing.
struct Tune { const char* name; int8_t value, step, least, most; };
#ifdef ELXIE_SIM_PROFILES
static Tune g_tune[6] = {{"Speed", ROAD_TABLE_SPEED, 1, 5, 30},
                         {"P", (int8_t)ROAD_PID_P, 2, 4, 60},
                         {"I", (int8_t)ROAD_PID_I, 1, 0, 20},
                         {"D", (int8_t)ROAD_PID_D, 1, 0, 20},
                         {"Corner", ROAD_CORNER_MM, 3, -30, 30},  // mm, + = turn later
                         {"Push", ROAD_KICK_PCT, 5, 0, 60}};
static uint8_t g_tuneAt = 0;
static void tune(int8_t change, int8_t next) {
  if (next) g_tuneAt = (uint8_t)((g_tuneAt + 6 + next) % 6);
  Tune& t = g_tune[g_tuneAt];
  if (change) t.value = (int8_t)constrain(t.value + change * t.step, (int)t.least, (int)t.most);
  char big[24], small[32];
  snprintf(big, sizeof big, "< %s %d >", t.name, (int)t.value);
  snprintf(small, sizeof small, "S%u P%u I%u D%u C%d U%d", (unsigned)g_tune[0].value, (unsigned)g_tune[1].value,
           (unsigned)g_tune[2].value, (unsigned)g_tune[3].value, (int)g_tune[4].value, (int)g_tune[5].value);
  flash(big, small, sfx::BEEP, 3000);
}
#else
static const Tune g_tune[6] = {{"Speed", ROAD_TABLE_SPEED, 0, 0, 0}, {"P", (int8_t)ROAD_PID_P, 0, 0, 0},
                               {"I", (int8_t)ROAD_PID_I, 0, 0, 0}, {"D", (int8_t)ROAD_PID_D, 0, 0, 0},
                               {"Corner", ROAD_CORNER_MM, 0, 0, 0}, {"Push", ROAD_KICK_PCT, 0, 0, 0}};
static void tune(int8_t, int8_t) {}
#endif

static uint8_t speedPct() {
  if (!pickSpeed()) return g_tune[0].value;
  return g_learning ? ROAD_SPEED_SLOW : road::curveSpeedPct(curve(), g_speed);
}

static float roadMmPerS(uint8_t pct) {
  float mmps, trim;
  uint8_t calPct;
  if (gridcmd::stepParams(&mmps, &trim, &calPct) && calPct) return mmps * pct / calPct;
  return ROAD_MMPS_PER_PCT * pct;
}

static void startRun(uint32_t now) {
  if (handInFront()) {  // it would stop at once
    flash("Too close!", "clear the road first", sfx::ERROR, 1500);
    return;
  }
  const SensorState& s = sensors.state();
  RoadEvent e;
  e.kind = RoadEvent::Kind::START;
  e.speed = g_speed;
  g_learning = mustLearn();
  if (!g_learning && !queue(e)) return;
  g_learnFrom = g_learnLined = g_learnRound = g_learnEnd = false;
  g_learnMmps = 0;
  g_learnLines = 0;
  g_blocked = false;
  g_runStart = now;
  g_lostPending = g_padPending = false;
  g_padSeenMm = g_padSeenMax = 0;
  g_marks = g_pushes = 0;
  g_line.start();
  g_yaw0 = s.yaw;
  g_counter.start(s.yaw, (float)mcfg::ROAD_CURVE_MIN_DEG);
  g_curves = 0;
  g_status[0] = 0;
  g_runHadRemote = remote.connected();
  g_abMs = g_liftMs = 0;
  g_choices = 0;
  g_wasTurning = false;
  g_faint = 0;
  g_bandMax = 0;
  const uint8_t pct = speedPct();
  const float mmps = roadMmPerS(pct);
  g_padMs = hasPad() ? (uint32_t)(ROAD_PAD_MM * 1000.0f / mmps) : ROAD_NO_ROAD_MS;
  g_followToken = motion.followRoad(pct, 600, mmps, roadMode());
  g_tooFast = pickSpeed() && !g_learning && !road::curveHolds(curve(), g_speed);
  if (g_tooFast)
    motion.setRoadLeave(pct * ROAD_TRACK_MM / (2 * g_radiusMm) * ROAD_LEAVE_STEER);
  road::Pid pid;
  pid.p = g_tune[1].value;
  pid.i = g_tune[2].value;
  pid.d = g_tune[3].value;
  motion.setRoadPid(pid);
  motion.setRoadBreaks(g_index == 3);  // 4.4
  motion.setRoadCorner(g_tune[4].value);
  motion.setRoadKick(g_tune[5].value);
  Serial.printf("[RoadRunner] speed %u%%, P %u I %u D %u, corner %d mm, push %d%%\n", (unsigned)pct, (unsigned)g_tune[1].value, (unsigned)g_tune[2].value, (unsigned)g_tune[3].value, (int)g_tune[4].value, (int)g_tune[5].value);
  lights.effect(en::effect::CHASE, 0x00C0FF);
  g_overlay = false;
  g_state = RUN;
  drawBase();
  Serial.printf("[RoadRunner] run %s at %s (%u%%)\n", kInfo[g_index].id, g_learning ? "learning lap" : kSpeedName[g_speed], (unsigned)pct);
}

static void countCurves() {
  if (g_counter.count() == g_curves) return;
  g_curves = g_counter.count();
  Serial.printf("[RoadRunner] curve %u\n", (unsigned)g_curves);
}

static void endRun(uint32_t now, RoadEnd how) {
  motion.stop();
  g_counter.finish(sensors.state().yaw);
  countCurves();
  RoadEvent e;
  e.kind = RoadEvent::Kind::END;
  e.end = how;
  const uint32_t until = how == RoadEnd::LOST && g_lostPending ? g_lostSince : now;  // following time, not the search
  e.followMs = until - g_runStart;
  if (!g_learning) queue(e);  // the FIFO has room: one START at most is ahead of it
  lights.off();
  Serial.printf("[RoadRunner] run end %u after %lu ms, turned %ld deg, %u curves\n", (unsigned)how,
                (unsigned long)e.followMs, (long)lroundf(sensors.state().yaw - g_yaw0), (unsigned)g_curves);
  Serial.printf("[RoadRunner] darkest that was not black: %u%%\n", (unsigned)g_faint);
  g_state = AFTER;
  g_learning = false;  // stopped before it was round: the next pat learns again
  g_blocked = false;  // ROAD_BLOCK says when it counts
  g_overlay = false;
  switch (how) {
    case RoadEnd::LOST:
      face.show(en::face::DIZZY);
      face.message("I'm lost!", "put me on the road");
      sound.playEffect(sfx::SAD);
      break;
    case RoadEnd::FINISH:
      face.message("Finish!", "");
      sound.playEffect(sfx::HAPPY);
      lights.effect(en::effect::PULSE, 0x00FF40);
      break;
    case RoadEnd::STOPPED: face.message("Stopped", ""); break;
    default: break;  // SAFETY, BLOCKED: the caller shows why
  }
  g_until = now + 2200;
  if (hasPad() && how != RoadEnd::FINISH) {
    Serial.printf("[RoadRunner] pad: %u of %u mm black, at most %u of 8 sensors (needs %u)\n", (unsigned)g_padSeenMm, (unsigned)ROAD_PAD_MM,
                  (unsigned)g_padSeenMax, (unsigned)ROAD_PAD_SENSORS);
#ifdef ELXIE_SIM_PROFILES
    if (how == RoadEnd::LOST || how == RoadEnd::STOPPED) {
      char small[32];
      snprintf(small, sizeof small, "pad %u/%umm, %u of 8", (unsigned)g_padSeenMm, (unsigned)ROAD_PAD_MM, (unsigned)g_padSeenMax);
      face.message(how == RoadEnd::LOST ? "I'm lost!" : "Stopped", small);
      g_until = now + 6000;
    }
#endif
  }
}

static void safetyStop(uint32_t now, const char* big, const char* small, RoadEnd how = RoadEnd::SAFETY) {  // the reason on the screen and serial
  endRun(now, how);
  face.message(big, small);
  Serial.printf("[RoadRunner] safety stop: %s%s%s\n", big, small[0] ? ", " : "", small);
}

// Safety first, in a run and in the surface check (nothing resumes by itself: the next run starts from Ready).
struct Danger { const char* big; const char* small; RoadEnd end; bool sound; };
static bool danger(bool a, bool b, uint32_t dtMs, Danger* d) {
  const SensorState& s = sensors.state();
  if (g_runHadRemote && !remote.connected()) {
    *d = {"Stopped", "Remote disconnected", RoadEnd::SAFETY, false};
    return true;
  }
  g_runHadRemote = remote.connected();
  if (motion.guardActive()) {
    *d = {"Stopped", "Edge detected", RoadEnd::SAFETY, false};
    return true;
  }
  g_abMs = (a && b) ? g_abMs + dtMs : 0;
  const bool driving = fabsf(motion.outLeft()) > 5.0f || fabsf(motion.outRight()) > 5.0f;
  const bool tilted = s.imuOk && (fabsf(s.pitch) > LIFT_STOP_DEG || fabsf(s.roll) > LIFT_STOP_DEG || s.accelZ < -0.3f);
  g_liftMs = ((driving || g_state == CHECK) && tilted) ? g_liftMs + dtMs : 0;
  if (g_abMs >= REMOTE_STOP_HOLD_MS) {
    *d = {"Stopped", "A+B", RoadEnd::SAFETY, true};
    return true;
  }
  if (g_liftMs >= LIFT_STOP_MS) {
    *d = {"Put me down", "", RoadEnd::SAFETY, true};
    return true;
  }
  if (handInFront()) {
    *d = {"Too close!", "something in front", RoadEnd::BLOCKED, true};
    return true;
  }
  return false;
}

// ---- the surface check: a pat starts it, then the run follows
static uint32_t g_checkToken = 0, g_checkStart = 0;
static void startCheck(uint32_t now) {
  if (handInFront()) {
    flash("Too close!", "clear the road first", sfx::ERROR, 1500);
    return;
  }
  g_runHadRemote = remote.connected();
  g_abMs = g_liftMs = 0;
  g_overlay = false;
  g_state = CHECK;
  g_checkStart = now;
  g_checkToken = motion.surfaceCheck();
  face.message("Sniff sniff...", "looking at the road");
  lights.effect(en::effect::PULSE, 0x00C0FF);
}

static void checkFailed(const char* big, const char* small) {
  sensors.clearSurface();  // back to the saved calibration
  toReady();
  flash(big, small, sfx::ERROR, 2500);
}

static void checkTick(uint32_t now, bool bPress, bool a, bool b, uint32_t dtMs) {
  Danger d;
  if (danger(a, b, dtMs, &d)) {
    checkFailed(d.big, d.small);
    Serial.printf("[RoadRunner] surface check stopped: %s %s\n", d.big, d.small);
    return;
  }
  if (bPress) {
    checkFailed("Stopped", "");
    return;
  }
  if (!motion.done(g_checkToken)) return;
  static const uint8_t kCh[8] = IR_LINE_CHANNELS;
  const IrCalibration& cal = sensors.calibration();
  uint16_t white[8], black[8];
  for (uint8_t i = 0; i < 8; ++i) {
    white[i] = cal.white[kCh[i]];
    black[i] = cal.black[kCh[i]];
  }
  road::Surface f;
  const road::SurfaceResult r = motion.surfaceState().result(white, black, &f);
  Serial.printf("[RoadRunner] surface check took %lu ms: %s\n", (unsigned long)(now - g_checkStart), r == road::SurfaceResult::OK ? "ok" : r == road::SurfaceResult::NO_ROAD ? "no road seen"
                : r == road::SurfaceResult::UNCLEAR ? "table too patterned" : "could not turn");
  const road::SurfaceCheck& c = motion.surfaceState();
  Serial.printf("[RoadRunner]   turns: %ld, %ld, %ld deg (tape at %ld), gyro zero %.2f deg/s\n", (long)lroundf(c.legDeg(0)), (long)lroundf(c.legDeg(1)),
                (long)lroundf(c.legDeg(2)), (long)lroundf(c.tapeDeg()), sensors.state().gyroZero);
  switch (r) {
    case road::SurfaceResult::NO_ROAD: checkFailed("I can't see", "put me on the road"); return;
    case road::SurfaceResult::UNCLEAR: checkFailed("Hard to see!", "try a plain table"); return;
    case road::SurfaceResult::NO_TURN: checkFailed("I can't turn", "check my wheels"); return;
    case road::SurfaceResult::OK: break;
  }
  for (uint8_t i = 0; i < 8; ++i)
    Serial.printf("[RoadRunner]   sensor %u: table %u tape %u%s\n", i + 1, f.white[i], f.black[i], (f.sawTape >> i) & 1 ? "" : " (estimated)");
  sensors.setSurface(f.white, f.black);
  g_state = READY;  // startRun can still refuse
  startRun(now);
}

// The learning lap: from the start line back to it, else from 1 s after the start until ELXIE has turned once round. Radius = way / full turn, the way from
// the speed: measured on the start line if there is one, else gridcal's, else the guess.
static void learnTick(uint32_t now) {
  const float yaw = sensors.state().yaw;
  if (!g_learnFrom) {
    if (now - g_runStart < ROAD_START_MS) return;
    g_learnFrom = true;
    g_learnYaw = yaw;
    g_learnAt = now;
  }
  const float turned = fabsf(yaw - g_learnYaw);
  const float enough = (g_learnLined ? (float)mcfg::ROAD_LINE_MISS_DEG : 360.0f) + (g_line.crossing() ? (float)mcfg::ROAD_LINE_WAIT_DEG : 0.0f);
  if (!g_learnRound && !g_learnEnd && turned < enough) {
    if (now - g_learnAt < ROAD_LEARN_MAX_MS) return;
    endRun(now, RoadEnd::STOPPED);
    face.message("No circle?", "put me on a circle");
    return;
  }
  const float mmps = g_learnLines ? g_learnMmps / g_learnLines : roadMmPerS(ROAD_SPEED_SLOW);
  const float lapMs = (now - g_learnAt) * (g_learnRound ? 1.0f : 360.0f / turned);
  const float radius = mmps * lapMs / 1000.0f / (2 * (float)M_PI);
  const road::Curve c = road::curveOf(radius);
  Serial.printf("[RoadRunner] circle learned (turned %ld deg%s): %lu ms round at %ld mm/s (%s), radius %ld mm = %s\n", (long)lroundf(turned), g_learnRound ? ", line to line" : "", (unsigned long)lroundf(lapMs),
                (long)lroundf(mmps), g_learnLines ? "start line" : "saved or guessed", (long)lroundf(radius), road::curveName(c));
  endRun(now, RoadEnd::STOPPED);
  g_radiusMm = radius;
  g_curveKnown = g_curveAsk = true;
  toReady();  // asks the child: is it that circle?
  sound.playEffect(sfx::HAPPY);
}

// The child changes the circle ELXIE learned (joystick), or says yes to it (pat).
static void changeCurve(int8_t step) {
  static const float kRadius[3] = {ROAD_CURVE_SMALL_MM, ROAD_CURVE_GUESS_MM, ROAD_CURVE_EASY_MM};
  g_radiusMm = kRadius[((uint8_t)curve() + 3 + step) % 3];
  sound.playEffect(sfx::BEEP);
  g_overlay = false;
  drawBase();
}
static void acceptCurve() {
  g_curveAsk = false;
  Serial.printf("[RoadRunner] circle: %s, radius %ld mm\n", road::curveName(curve()), (long)lroundf(g_radiusMm));
  if (curve() == road::Curve::EASY) {  // every speed would stay on it, so no star could be won: the next pat learns another one
    g_curveKnown = false;
    flash("Too easy!", "try a smaller circle", sfx::BEEP, 4000);
    return;
  }
  flash(road::curveName(curve()), "now pick a speed", sfx::HAPPY, 1500);
}

static void runTick(uint32_t now, bool bPress, bool a, bool b, uint32_t dtMs) {
  const SensorState& s = sensors.state();
  Danger d;
  if (danger(a, b, dtMs, &d)) {
    safetyStop(now, d.big, d.small, d.end);
    if (d.sound) sound.playEffect(sfx::ERROR);
    return;
  }
  if (bPress) {
    endRun(now, RoadEnd::STOPPED);
    return;
  }
  if (now - g_traceAt >= 100) {  // serial, for tuning: the 8 sensors, the tape's position, the wheels
    g_traceAt = now;
    const road::View v = road::look(s.line);
    Serial.printf("[Road] %lu | %u %u %u %u %u %u %u %u | pos %ld%s | L %ld R %ld | yaw %ld\n", (unsigned long)(now - g_runStart),
                  s.line[0], s.line[1], s.line[2], s.line[3], s.line[4], s.line[5], s.line[6], s.line[7],
                  (long)lroundf(v.position), v.seen ? "" : " (no tape)", (long)lroundf(motion.outLeft()),
                  (long)lroundf(motion.outRight()), (long)lroundf(s.yaw - g_yaw0));
  }
  // corners and junctions: no line, or a wide one, is expected while ELXIE turns
  bool turning = false;
  {
    const road::Follower& road = motion.roadState();
    if (road.choices() != g_choices) {
      g_choices = road.choices();
      Serial.printf("[RoadRunner] %s (%ld mm/s)\n", road::choiceName(road.lastChoice()), (long)lroundf(road.mmPerS()));
    }
    if (road.lost()) {  // turned, and found no road
      if (!road.searchedOut()) g_lostPending = false;  // else: lost since the tape was gone, not after the search
      if (road.stuck()) Serial.println("[RoadRunner] could not turn (wheels stuck or battery weak)");
      endRun(now, RoadEnd::LOST);
      return;
    }
    turning = road.turning();
    if (g_wasTurning && !turning) Serial.printf("[RoadRunner] turned %ld deg\n", (long)lroundf(road.turnedDeg()));
    g_wasTurning = turning;
  }
  // lost: no line for ROAD_LOST_MS
  if (turning) {
    g_lostPending = false;
  } else if (!roadSeen()) {
    if (!g_lostPending) {
      g_lostPending = true;
      g_lostSince = now;
    }
    const bool left = g_tooFast && now - g_runStart >= ROAD_LEAVE_MS;
    if (now - g_lostSince >= (uint32_t)(left ? ROAD_LEAVE_LOST_MS : motion.roadState().searching() ? ROAD_CIRCLE_SEARCH_MS : ROAD_LOST_MS)) {
      endRun(now, RoadEnd::LOST);
      return;
    }
  } else {
    g_lostPending = false;
  }
  if (!roadSeen() || turning)
    for (uint8_t i = 0; i < 8; ++i)
      if (s.line[i] < LINE_THRESHOLD && s.line[i] > g_faint) g_faint = s.line[i];
  if (hasPad()) g_padMs = (uint32_t)(ROAD_PAD_MM * 1000.0f / motion.roadState().mmPerS());  // speed as measured
  // finish pad: most sensors on black
  uint8_t black = 0;
  for (uint8_t i = 0; i < 8; ++i) black += sensors.lineAt(i) ? 1 : 0;
  if (!turning && black >= ROAD_BRANCH_SENSORS) {
    if (!g_bandMax) g_bandSince = now;
    if (black > g_bandMax) g_bandMax = black;
  } else if (g_bandMax) {
    Serial.printf("[RoadRunner] black band: %lu ms, %u of 8 sensors\n", (unsigned long)(now - g_bandSince), (unsigned)g_bandMax);
    g_bandMax = 0;
  }
  if (!turning && now - g_runStart >= ROAD_START_MS && black > g_padSeenMax) g_padSeenMax = black;
  // The start line of a circle (4.2, 4.5, 4.6): a strip of tape across the road, counted when it is behind the bar.
  // At a slant too: the sensors then go black one after the other.
  if (g_index == 1 || pickSpeed()) {
    if (g_line.update(road::look(s.line).black, dtMs)) {
      g_marks++;
      if (g_learning) {
        if (g_line.mmPerS() > 0) {
          const float guess = roadMmPerS(ROAD_SPEED_SLOW);
          g_learnMmps += constrain(g_line.mmPerS(), guess * 0.4f, guess * 1.8f);
          g_learnLines++;
        }
        if (!g_learnLined && fabsf(s.yaw - g_yaw0) < 90) {  // the first time over it, soon after the start: measure from here
          g_learnFrom = g_learnLined = true;
          g_learnYaw = s.yaw;
          g_learnAt = now;
        } else if (g_learnLined && fabsf(s.yaw - g_learnYaw) >= mcfg::ROAD_LINE_MIN_DEG) {
          g_learnRound = true;
        } else if (!g_learnLined && g_learnFrom && fabsf(s.yaw - g_yaw0) >= mcfg::ROAD_LINE_MIN_DEG) {
          g_learnEnd = true;
        }
      }
      // Once round must be about 360 degrees from line to line: anything else is the gyro, or a line missed.
      Serial.printf("[RoadRunner] start line %u: %u sensors in %lu ms, slant %ld deg, %ld mm/s (0 = not measured), turned %ld deg, %ld since the last\n",
                    (unsigned)g_marks, (unsigned)g_line.sensors(), (unsigned long)g_line.crossMs(), (long)lroundf(g_line.slantDeg()),
                    (long)lroundf(g_line.mmPerS()), (long)lroundf(s.yaw - g_yaw0), (long)lroundf(s.yaw - (g_marks > 1 ? g_lineYaw : g_yaw0)));
      g_lineYaw = s.yaw;
    }
  }
  // Strips of tape side by side leave thin gaps: a short one does not start the count again.
  if (!turning && black >= ROAD_PAD_SENSORS && now - g_runStart >= ROAD_START_MS) {
    if (!g_padPending) {
      g_padPending = true;
      g_padSince = now;
    }
    g_padLast = now;
    const uint16_t mm = (uint16_t)((now - g_padSince) * motion.roadState().mmPerS() / 1000.0f);
    if (mm > g_padSeenMm) g_padSeenMm = mm;
    if (now - g_padSince >= g_padMs) {
      endRun(now, hasPad() ? RoadEnd::FINISH : RoadEnd::LOST);
      return;
    }
  } else if (turning || now - g_padLast > ROAD_PAD_GAP_MS) {
    g_padPending = false;
  }
  g_counter.update(s.yaw, dtMs);
  countCurves();
  if (motion.roadState().pushes() != g_pushes) {
    g_pushes = motion.roadState().pushes();
    Serial.printf("[RoadRunner] stuck at %ld deg: push %u\n", (long)lroundf(s.yaw - g_yaw0), (unsigned)g_pushes);
  }
  if (g_learning) learnTick(now);
  if (g_state == RUN && motion.done(g_followToken)) endRun(now, RoadEnd::STOPPED);  // the follow job ended by itself (10 min limit)
}

static void showHint() {
  switch (g_index) {
    case 0: flash("Follow me!", "then lift me off", sfx::BEEP, 2500); break;
    case 1: flash("Round we go", "put me on the circle", sfx::BEEP, 2500); break;
    case 3: flash("Lost?", "fix the road, try again", sfx::BEEP, 2500); break;
    case 4:
    case 5: flash("Try a speed", "joystick, then pat", sfx::BEEP, 2500); break;
    default: flash("Build a road", "end it on a pad", sfx::BEEP, 2500); break;
  }
}

static void reward(uint32_t now, const char* big, const char* small) {  // in a run: over its screen, ELXIE goes on
  if (g_state == RUN) {
    flash(big, small, sfx::LEVELUP, 2000);
    return;
  }
  face.message(big, small);
  sound.playEffect(sfx::LEVELUP);
  if (g_state == AFTER) g_until = now + 2500;
}

// ---- the mission engine: one step per control tick
static void stepRunner(uint32_t now) {
  const SensorState& s = sensors.state();
  mission::Observation obs;
  obs.leftOut = (int16_t)lroundf(motion.outLeft() * 2.55f);
  obs.rightOut = (int16_t)lroundf(motion.outRight() * 2.55f);
  obs.touch = s.touch[0];
  obs.distanceCm = s.distanceCm >= US_MAX_CM ? (int16_t)-1 : (int16_t)lroundf(s.distanceCm < 1.0f ? 1.0f : s.distanceCm);
  obs.road.following = g_state == RUN && !g_learning;
  obs.road.speed = g_speed;
  obs.road.turnDeg = g_state == RUN ? (int32_t)lroundf(s.yaw - g_yaw0) : 0;
  obs.road.curves = g_curves;
  obs.road.marks = g_marks;
  obs.road.crossing = g_state == RUN && g_line.crossing();
  if (g_fifoN) {
    obs.roadEvent = g_fifo[0];
    for (uint8_t i = 1; i < g_fifoN; ++i) g_fifo[i - 1] = g_fifo[i];
    g_fifoN--;
  }
  const mission::StepResult r = g_runner.step(now, obs);

  bool ask = false;
  for (uint8_t i = 0; i < r.feedbackCount; ++i) {
    const mission::Feedback& f = r.feedback[i];
    char big[24], small[32];
    switch (f.kind) {
      case FeedbackKind::INVITE:
        snprintf(big, sizeof big, "%s %s", kInfo[g_index].id, kInfo[g_index].title);
        face.message(big, kInfo[g_index].goal);
        sound.playEffect(sfx::LEVELUP);
        g_until = now + 2500;
        break;
      case FeedbackKind::ROAD_GOAL:
        snprintf(g_status, sizeof g_status, "%u s! Now lift me", (unsigned)f.arg);
        sound.playEffect(sfx::HAPPY);
        if (g_state == RUN && !g_overlay) drawBase();
        break;
      case FeedbackKind::ROAD_LAP:
        snprintf(g_status, sizeof g_status, "Lap %u!", (unsigned)f.arg);
        sound.playEffect(sfx::HAPPY);
        Serial.printf("[RoadRunner] lap %u\n", (unsigned)f.arg);
        if (g_state == RUN && !g_overlay) drawBase();
        break;
      case FeedbackKind::ROAD_FINISH:
        snprintf(small, sizeof small, "%u s on the road", (unsigned)f.arg);
        face.message("Finish!", small);
        break;
      case FeedbackKind::ROAD_LOST:
        if (g_index == 3) face.message("I'm lost!", "now fix the road");
        else if (pickSpeed()) face.message("Too fast!", "try a slower speed");
        break;
      case FeedbackKind::ROAD_TRY: break;  // the run's own screen says enough
      case FeedbackKind::ROAD_ASK: ask = true; break;
      case FeedbackKind::ROAD_BLOCK:  // 4.1 roadblock, 4.7 toll gate
        g_blocked = true;
        face.message(g_index == 6 ? "Toll gate!" : "Roadblock!", g_index == 6 ? "hand away, pat to pay" : "hand away, then pat");
        Serial.println("[RoadRunner] stopped for a hand: a pat goes on");
        break;
      case FeedbackKind::ROAD_EXTRA:  // the second star comes with the first one
        reward(now, g_index == 0 ? "Roadblock done!" : g_index == 4 ? "Good climb!" : "Both ways!",
               g_index == 4 ? "now a slower lap" : "star 2 after star 1");
        Serial.println("[RoadRunner] second star goal met, waiting for the first star");
        break;
      case FeedbackKind::ROAD_STARS:
        if (r.phase == Phase::RUNNING) {  // the star that ends the attempt: "Saving..." follows
          snprintf(small, sizeof small, "%u of 3 stars! Go on", (unsigned)f.arg);
          reward(now, "Well done!", small);
        }
        Serial.printf("[RoadRunner] stars so far: %u\n", (unsigned)f.arg);
        break;
      case FeedbackKind::HINT_NUDGE:
        if (g_curveAsk) break;  // the question stays on the screen
        if (g_state == READY) showHint();
        break;
      case FeedbackKind::CELEBRATE:
        snprintf(small, sizeof small, "%.*s saved", (int)(f.arg > 3 ? 3 : f.arg), "***");
        face.message(g_index == 6 ? "ELXIE Licence!" : "Well done!", small);
        if (f.arg >= 3 || g_index == 6) {
          sound.playMelody(3);  // victory
          lights.effect(en::effect::RAINBOW, 0);
        } else {
          sound.playEffect(sfx::LEVELUP);
          lights.effect(en::effect::PULSE, 0x00FF40);
        }
        g_state = DONE;
        g_until = now + (g_index == 6 ? 6000 : 4000);
        break;
      case FeedbackKind::SAVE_PROBLEM: face.message("Oops", "Can't save"); break;
      default: break;
    }
  }
  if (ask && g_state != DONE) {
    if (g_state == RUN) endRun(now, RoadEnd::STOPPED);
    face.message(g_index == 0 ? "A different spot?" : "A different fix?", "pat = yes  B = no");
    sound.playEffect(sfx::BEEP);
    g_state = ASK;
    g_until = now + ROAD_ASK_MS;
    resetInput();
  }

  switch (r.phase) {
    case Phase::RUNNING:
      if (g_leaving && !g_fifoN) {  // left with no stars: nothing to save
        g_runner.cancel(now);
        g_leaving = false;
        g_leave = true;
      }
      break;
    case Phase::EVALUATING:
      g_leaving = false;
      if (g_state != DONE && g_state != NOTICE) {
        motion.stop();
        face.message("Saving...", "");
        g_state = DONE;
        g_until = now + 60000;  // the CELEBRATE (or the failure) decides
      }
      break;
    case Phase::COMPLETED:
      if (g_state == DONE && (int32_t)(now - g_until) >= 0) g_leave = true;
      break;
    case Phase::CANCELLED:
      if (g_state != NOTICE && g_state != OFF) notice("Mission ended", "", 2000);
      break;
    case Phase::FAILED:
      if (g_state != NOTICE && g_state != OFF) notice("Oops", "Can't save", 3000);
      break;
    default:
      break;
  }
}

// ---- public
void begin(mission::ProfilePort* profile, mission::ProgressPort* progress) {
  g_ready = profile && progress;
  g_runner.begin(profile, progress);
}

bool active() { return g_state != OFF; }
bool savePending() { return g_runner.phase() == Phase::EVALUATING; }

bool takeLeave() {
  const bool r = g_leave;
  g_leave = false;
  return r;
}

void start(uint8_t missionId) {
  g_leave = g_leaving = g_blocked = false;
  sensors.clearSurface();
  g_fifoN = 0;
  g_status[0] = 0;
  g_overlay = false;
  g_speed = 1;
  g_curveKnown = g_curveAsk = g_learning = false;
  g_radiusMm = ROAD_CURVE_GUESS_MM;
  resetInput();
  lights.off();
  if (missionId < (uint8_t)MissionId::M4_1 || missionId > (uint8_t)MissionId::M4_7 || !g_ready) {
    g_state = PREP;
    notice("Not available", "missions need a profile", 2500);
    return;
  }
  g_index = (uint8_t)(missionId - (uint8_t)MissionId::M4_1);
  const MissionRunner::BeginResult b = g_runner.startAttempt(static_cast<MissionId>(missionId), millis());
  Serial.printf("[RoadRunner] start %s: %d\n", kInfo[g_index].id, (int)b);
  g_state = PREP;
  switch (b) {
    case MissionRunner::BeginResult::OK: g_until = millis() + 2500; break;
    case MissionRunner::BeginResult::LOCKED: notice("Locked", "finish Adventure 3", 2500); break;
    case MissionRunner::BeginResult::NO_PROFILE: notice("Who's playing?", "select a profile", 2500); break;
    case MissionRunner::BeginResult::BUSY: notice("Wait", "still saving", 2000); break;
    default: notice("Oops", "can't load progress", 2500); break;
  }
}

void end() {
  sensors.keepGyroZero(false);
  if (g_state == OFF) return;
  motion.stop();
  sensors.clearSurface();  // the next mission may be on another table
  if (g_runner.phase() == Phase::PREPARING || g_runner.phase() == Phase::RUNNING) g_runner.cancel(millis());
  lights.off();
  g_state = OFF;
  Serial.println("[RoadRunner] Road Runner off");
}

void service() {
  if (g_state == OFF && g_runner.phase() == Phase::EVALUATING) g_runner.step(millis(), mission::Observation());
}

void onCard(int8_t) {}

void tick(uint32_t dtMs) {
  sensors.keepGyroZero(g_state == READY || g_state == AFTER);
  if (g_state == OFF) return;
  const uint32_t now = millis();
  const SensorState& s = sensors.state();

  const bool touch = s.touch[0];
  if (!touch) g_ignoreTouch = false;
  const bool touchPress = touch && !g_prevTouch && !g_ignoreTouch;
  const bool a = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  const bool b = remote.button(REMOTE_BTN_B);
  const bool aPress = a && !g_prevA && !b && g_prevRemote;
  const bool bPress = b && !g_prevB && !a && g_prevRemote;
  g_prevRemote = remote.connected();
  g_prevTouch = touch;
  g_prevA = a;
  g_prevB = b;
  const int8_t jx = remote.joyX();
  const int8_t jy = remote.joyY();
  int8_t joyStep = 0, joyStepY = 0;  // one step each time the stick is pushed
  if (!g_joyLatch && (jx > 60 || jx < -60)) {
    g_joyLatch = true;
    joyStep = jx > 0 ? 1 : -1;
  } else if (!g_joyLatch && (jy > 60 || jy < -60)) {
    g_joyLatch = true;
    joyStepY = jy > 0 ? 1 : -1;
  } else if (jx > -30 && jx < 30 && jy > -30 && jy < 30) {
    g_joyLatch = false;
  }

  if (g_overlay && (g_state == READY || g_state == RUN) && (int32_t)(now - g_until) >= 0) {
    g_overlay = false;
    drawBase();
  }

  switch (g_state) {
    case NOTICE:
      if ((int32_t)(now - g_until) >= 0) g_leave = true;
      return;
    case PREP:
      if (bPress) {
        g_runner.cancel(now);
        g_leave = true;
        return;
      }
      if (g_runner.phase() == Phase::RUNNING && (int32_t)(now - g_until) >= 0) toReady();
      break;
    case READY:
      if (bPress) {
        if (queueKind(RoadEvent::Kind::LEAVE)) g_leaving = true;
      } else if ((joyStep || joyStepY) && !pickSpeed()) {
        tune(joyStep, (int8_t)-joyStepY);  // up = the one before
      } else if (joyStepY && g_curveKnown) {  // another circle
        g_curveKnown = g_curveAsk = false;
        flash("New circle", "pat: I learn it", sfx::BEEP, 1500);
      } else if (g_curveAsk && (joyStep || aPress || touchPress)) {
        if (joyStep) changeCurve(joyStep);
        else acceptCurve();
      } else if (joyStep && !mustLearn()) {
        g_speed = (uint8_t)((g_speed - 1 + 3 + joyStep) % 3 + 1);
        sound.playEffect(sfx::BEEP);
        g_overlay = false;
        drawBase();
      } else if (aPress || touchPress) {
        if (g_blocked && sensors.surfaceKnown() && roadSeen()) startRun(now);  // still on the same road
        else if (sensors.state().imuOk && !sensors.state().gyroReady && g_holdStill < 2) {  // its gyro's zero is not known yet
          ++g_holdStill;  // (a gyro that is never quiet: go on with what there is)
          flash("Hold still", "let go, then pat", sfx::BEEP, 1500);
        }
        else if (sensors.state().imuOk) startCheck(now);
        else if (!roadSeen()) flash("I can't see", "the road under me", sfx::ERROR, 1500);  // no gyro: the saved calibration
        else startRun(now);
      } else if (!g_overlay && roadLikely() != g_lastSeen) {
        g_lastSeen = roadLikely();
        drawBase();
      }
      break;
    case CHECK:
      checkTick(now, bPress, a, b, dtMs);
      break;
    case RUN:
      runTick(now, bPress, a, b, dtMs);
      break;
    case AFTER:
      if (bPress) {  // leave, as in Ready: no need to wait
        if (queueKind(RoadEvent::Kind::LEAVE)) g_leaving = true;
      } else if (g_blocked && (aPress || touchPress) && roadSeen() && !handInFront()) startRun(now);  // no need to wait
      else if ((int32_t)(now - g_until) >= 0) toReady();
      break;
    case ASK:  // pat (or A) = yes; B or no pat in ROAD_ASK_MS = no
      if (touchPress || aPress) {
        if (queueKind(RoadEvent::Kind::ANSWER, true)) toReady();
      } else if (bPress || (int32_t)(now - g_until) >= 0) {
        if (queueKind(RoadEvent::Kind::ANSWER, false)) {
          toReady();
          flash(g_index == 0 ? "Another spot!" : "Another fix!", "then pat to go", sfx::BEEP, 2000);
        }
      }
      break;
    case DONE:
    case OFF:
      break;
  }
  stepRunner(now);
  if ((g_state == RUN || g_state == CHECK) && g_runner.phase() != Phase::RUNNING) motion.stop();
}

}  // namespace roadrun
