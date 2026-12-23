#include "card_magic.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../games/missions/MissionRunner.h"
#include "../games/missions/adventure2/Adventure2Rules.h"
#include "blocks_config.h"
#include "card_reader.h"
#include "face.h"
#include "grid.h"
#include "grid_step.h"
#include "lights.h"
#include "motion.h"
#include "platform.h"
#include "remote_link.h"
#include "sensor_hub.h"
#include "sound.h"
#include "vm/opcodes_gen.h"

namespace cardmagic {

namespace en = elx::enums;
namespace adv2 = mission::adv2;
using mission::CardEvent;
using mission::FeedbackKind;
using mission::MissionRunner;
using mission::Phase;

enum State : uint8_t { OFF, NOTICE, PREP, BUILD, RUN, ASK, DONE };
static State g_state = OFF;
static bool g_leave = false;
static bool g_ready = false;  // ports given: missions can run
static MissionRunner g_runner;

static uint8_t g_index = 0;  // 0..5 = 2.1..2.6
static uint8_t g_program[adv2::kMaxSteps];
static uint8_t g_count = 0;  // kept in step with the mission's CARD_ADDED / REMOVED / CLEARED replies
static uint8_t g_secret = 0;  // 2.4: CARD_SECRET
static uint8_t g_stars = 0;   // earned so far in this attempt (CARD_STARS)
static bool g_leaving = false;
static uint32_t g_until = 0;  // NOTICE / DONE / ASK end; a short message's end in BUILD
static bool g_redraw = false;
static const uint32_t kAnswerMs = 15000;  // 2.4: time to pat, or to take GO out and feed it again

// One card event per control tick goes into the next observation.
static CardEvent g_pending;
static bool g_hasPending = false;
static bool queue(CardEvent::Kind k, uint8_t code = 0, bool yes = false) {
  if (g_hasPending) return false;  // cards are 150 ms apart: never two in one 10 ms tick
  g_pending = CardEvent();
  g_pending.kind = k;
  g_pending.code = code;
  g_pending.yes = yes;
  g_hasPending = true;
  return true;
}

// ---- input (fresh presses only)
static bool g_prevTouch = true, g_ignoreTouch = true, g_prevA = true, g_prevB = true;
static uint32_t g_abMs = 0, g_liftMs = 0;
static void resetInput() {
  g_prevTouch = g_ignoreTouch = sensors.state().touch[0];
  g_prevA = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  g_prevB = remote.button(REMOTE_BTN_B);
}

// ---- screens
static void drawBuild() {
  const adv2::MissionInfo& mi = adv2::info(g_index);
  if (!mi.childProgram) {  // 2.4: ELXIE's plan, to read and predict before GO
    uint8_t plan[adv2::kMaxSteps];
    const uint8_t n = adv2::secretProgram(g_secret, plan);
    char rows[adv2::kMaxSteps][18];
    const char* items[adv2::kMaxSteps];
    for (uint8_t i = 0; i < n; ++i) {
      snprintf(rows[i], sizeof rows[i], "%u %s", (unsigned)(i + 1), adv2::stepName(plan[i]));
      items[i] = rows[i];
    }
    face.menu("Place guess, then GO", items, n, n, "");
    return;
  }
  if (g_count == 0) {
    face.message(mi.title, "on 14 facing up: cards");
    return;
  }
  char big[24], small[32];
  snprintf(big, sizeof big, "%u/%u %s", (unsigned)g_count, (unsigned)adv2::kMaxSteps, adv2::stepName(g_program[g_count - 1]));
  snprintf(small, sizeof small, "%s - GO to run", mi.goal);
  face.message(big, small);
}

static void flash(const char* big, const char* small, uint8_t fx, uint32_t ms) {  // then back to the cards
  face.message(big, small);
  sound.playEffect(fx);
  g_until = millis() + ms;
  g_redraw = true;
}

static void notice(const char* big, const char* small, uint32_t ms) {  // then back to the menu
  motion.stop();
  lights.off();
  face.message(big, small);
  g_state = NOTICE;
  g_until = millis() + ms;
}

// ---- running a program: one step at a time, grid steps and gyro turns through Motion
enum Phase2 : uint8_t { START_STEP, WAIT_MOTION, WAIT_TIME, PAUSE };
static uint8_t g_prog[adv2::kMaxSteps];
static uint8_t g_len = 0, g_idx = 0;
static Phase2 g_phase = START_STEP;
static uint32_t g_token = 0, g_waitUntil = 0;
static grid::Nav g_nav;
static mission::CardRun g_rep;
static float g_mmps = 0, g_trim = 0;
static uint8_t g_pct = GRID_SPEED_DEFAULT;

static void endRun(const char* why) {  // why: a safety stop's message
  motion.stop();
  lights.off();
  Serial.printf("[Magic] run %s: %u/%u steps, square %u%s\n", why ? "stopped" : "ended", (unsigned)g_rep.done,
                (unsigned)g_rep.count, (unsigned)g_nav.square, g_rep.offMat ? " (off the mat)" : "");
  CardEvent e;
  e.kind = CardEvent::Kind::RUN_DONE;
  e.run = g_rep;
  g_pending = e;
  g_hasPending = true;  // a run report always goes in (nothing else is queued while running)
  g_state = BUILD;
  if (why) {
    face.message(why, "put me back on 14");
    sound.playEffect(sfx::ERROR);
    g_until = millis() + 2500;
    g_redraw = true;
  }
}

static void go() {
  const bool secretGame = !adv2::info(g_index).childProgram;
  g_len = 0;
  if (secretGame) g_len = adv2::secretProgram(g_secret, g_prog);
  else
    for (uint8_t i = 0; i < g_count; ++i) g_prog[g_len++] = g_program[i];
  if (g_len == 0) {
    flash("No cards yet", "add cards, then GO", sfx::ERROR, 1500);
    return;
  }
  bool needsGrid = false;
  for (uint8_t i = 0; i < g_len; ++i)
    if (g_prog[i] == adv2::FORWARD) needsGrid = true;
  if (needsGrid && !gridcmd::stepParams(&g_mmps, &g_trim, &g_pct)) {
    flash("Grid not ready", "run CALIBRATE_GRID", sfx::ERROR, 2500);
    return;
  }
  g_rep = mission::CardRun();
  g_rep.count = g_len;
  g_rep.secret = g_secret;
  for (uint8_t i = 0; i < g_len; ++i) g_rep.steps[i] = g_prog[i];
  g_nav.reset();  // the child put ELXIE on 14 facing up
  g_rep.path[g_rep.pathLen++] = g_nav.square;
  g_idx = 0;
  g_phase = START_STEP;
  g_liftMs = g_abMs = 0;
  g_redraw = false;
  g_state = RUN;
  lights.off();
  Serial.printf("[Magic] GO: %u steps\n", (unsigned)g_len);
}

static void runTick(uint32_t now) {
  switch (g_phase) {
    case START_STEP: {
      if (g_idx >= g_len) {
        endRun(nullptr);
        return;
      }
      const uint8_t st = g_prog[g_idx];
      char big[24], small[24];
      snprintf(big, sizeof big, "%u %s", (unsigned)(g_idx + 1), adv2::stepName(st));
      snprintf(small, sizeof small, "square %u", (unsigned)g_nav.square);
      face.message(big, small);
      switch (st) {
        case adv2::FORWARD:
          if (!g_nav.ahead()) {  // would leave the mat: don't move
            g_rep.offMat = true;
            endRun(nullptr);
            return;
          }
          g_token = motion.gridStep(g_mmps, g_trim, false, g_pct);
          g_phase = WAIT_MOTION;
          break;
        case adv2::LEFT:
        case adv2::RIGHT:
          g_token = motion.turn(st == adv2::LEFT, GRID_TURN_DEG);
          g_phase = WAIT_MOTION;
          break;
        case adv2::SPIN:
          g_token = motion.turn(false, 360);
          g_phase = WAIT_MOTION;
          break;
        case adv2::BEEP:
          sound.playEffect(sfx::BEEP);
          g_waitUntil = now + 500;
          g_phase = WAIT_TIME;
          break;
        case adv2::HAPPY:
          face.show(en::face::HAPPY);
          sound.playEffect(sfx::HAPPY);
          lights.effect(en::effect::PULSE, 0xFFC000);
          g_waitUntil = now + 1200;
          g_phase = WAIT_TIME;
          break;
        case adv2::LIGHTS:
          lights.effect(en::effect::BLINK, 0xFFFFFF);
          g_waitUntil = now + 1000;
          g_phase = WAIT_TIME;
          break;
        default:  // WAIT (Back is never in a program)
          g_waitUntil = now + 1000;
          g_phase = WAIT_TIME;
          break;
      }
      return;
    }
    case WAIT_MOTION: {
      if (!motion.done(g_token)) return;
      const uint8_t st = g_prog[g_idx];
      if (st == adv2::FORWARD) {
        const grid::Step& gs = motion.gridState();
        if (gs.running() || gs.result() != grid::OK) {  // stopped (edge guard) or no line: position unknown
          Serial.printf("[Magic] grid step failed: %s\n", gs.running() ? "stopped" : grid::resultName(gs.result()));
          endRun(nullptr);
          return;
        }
        g_nav.forward();
        if (g_rep.pathLen < adv2::kMaxSteps + 1) g_rep.path[g_rep.pathLen++] = g_nav.square;
      } else if (st == adv2::LEFT || st == adv2::RIGHT) {
        g_nav.turn(st == adv2::LEFT);
      }
      g_rep.done = (uint8_t)(g_idx + 1);
      ++g_idx;
      g_waitUntil = now + 300;
      g_phase = PAUSE;
      return;
    }
    case WAIT_TIME:
      if ((int32_t)(now - g_waitUntil) < 0) return;
      lights.off();
      g_rep.done = (uint8_t)(g_idx + 1);
      ++g_idx;
      g_waitUntil = now + 300;
      g_phase = PAUSE;
      return;
    case PAUSE:
      if ((int32_t)(now - g_waitUntil) >= 0) g_phase = START_STEP;
      return;
  }
}

// ---- the mission engine: one step per control tick, feedback shown here
static void stepRunner(uint32_t now) {
  mission::Observation obs;  // Adventure 2 watches cards and runs, not the wheels
  obs.touch = sensors.state().touch[0];
  if (g_hasPending) {
    obs.card = g_pending;
    g_hasPending = false;
  }
  const mission::StepResult r = g_runner.step(now, obs);

  uint8_t resultMsg = adv2::MSG_NONE;
  bool won = false, ask = false;
  for (uint8_t i = 0; i < r.feedbackCount; ++i) {
    const mission::Feedback& f = r.feedback[i];
    switch (f.kind) {
      case FeedbackKind::INVITE: {
        const adv2::MissionInfo& mi = adv2::info(g_index);
        char big[24];
        snprintf(big, sizeof big, "%s %s", mi.id, mi.title);
        face.message(big, mi.goal);
        sound.playEffect(sfx::LEVELUP);
        g_until = now + 2500;
        break;
      }
      case FeedbackKind::CARD_ADDED:
        if (g_count < adv2::kMaxSteps) g_program[g_count++] = f.arg;
        Serial.printf("[Magic] card %u: %s\n", (unsigned)g_count, adv2::stepName(f.arg));
        g_redraw = false;
        drawBuild();
        sound.playEffect(sfx::BEEP);
        break;
      case FeedbackKind::CARD_REMOVED: {
        if (g_count) --g_count;
        char small[24];
        snprintf(small, sizeof small, "removed %s", adv2::stepName(f.arg));
        flash("Oops!", small, sfx::BEEP, 1200);
        break;
      }
      case FeedbackKind::CARDS_CLEARED:
        g_count = 0;
        flash("Cleared", "start again", sfx::SAD, 1200);
        break;
      case FeedbackKind::CARD_REFUSED:
        switch (f.arg) {
          case adv2::REFUSED_FULL: flash("Full!", "5 cards max", sfx::ERROR, 1500); break;
          case adv2::REFUSED_NOT_ALLOWED: flash("Not on the grid", "no Back here", sfx::ERROR, 1500); break;
          case adv2::REFUSED_NOT_NOW: flash("Secret mission", "just use GO", sfx::BEEP, 1500); break;
          default: flash("Oops?", "no cards yet", sfx::ERROR, 1200); break;
        }
        break;
      case FeedbackKind::CARD_SECRET: g_secret = f.arg; break;
      case FeedbackKind::CARD_RESULT: resultMsg = f.arg; break;
      case FeedbackKind::CARD_ASK: ask = true; break;
      case FeedbackKind::CARD_STARS:
        g_stars = f.arg;
        won = true;
        break;
      case FeedbackKind::CELEBRATE: {  // saved: only now the stars are real
        char small[24];
        snprintf(small, sizeof small, "%u of 3 stars", (unsigned)f.arg);  // as Adventure 1
        face.message("Well done!", small);
        if (f.arg >= 3) {
          sound.playMelody(3);  // victory
          lights.effect(en::effect::RAINBOW, 0);
        } else {
          sound.playEffect(sfx::LEVELUP);
          lights.effect(en::effect::PULSE, 0x00FF40);
        }
        g_state = DONE;
        g_until = now + 4000;
        break;
      }
      case FeedbackKind::SAVE_PROBLEM:
        face.message("Oops", "Can't save");
        break;
      default:
        break;
    }
  }
  if (resultMsg != adv2::MSG_NONE && g_state != DONE) {
    char small[40];
    if (won) snprintf(small, sizeof small, "%.*s %s", (int)(g_stars > 3 ? 3 : g_stars), "***", adv2::msgSmall(resultMsg));
    else snprintf(small, sizeof small, "%s", adv2::msgSmall(resultMsg));
    face.message(adv2::msgBig(resultMsg), small);
    sound.playEffect(ask ? sfx::BEEP : (won ? sfx::LEVELUP : sfx::SAD));
    if (ask) {
      g_state = ASK;
      g_until = now + kAnswerMs;
      resetInput();
    } else {
      g_until = now + 3000;
      g_redraw = true;
    }
    Serial.printf("[Magic] %s: %s %s\n", adv2::info(g_index).id, adv2::msgBig(resultMsg), small);
  }

  switch (r.phase) {
    case Phase::RUNNING:
      if (g_state == PREP && (int32_t)(now - g_until) >= 0) {
        g_state = BUILD;
        drawBuild();
      }
      if (g_leaving) {  // left with no stars: nothing to save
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
    case Phase::CANCELLED:  // the child changed (profile card) or the mission was left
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
  g_leave = g_leaving = g_hasPending = false;
  g_count = g_secret = g_stars = 0;
  g_redraw = false;
  resetInput();
  lights.off();
  const mission::MissionId id = static_cast<mission::MissionId>(missionId);
  if (missionId < (uint8_t)mission::MissionId::M2_1 || missionId > (uint8_t)mission::MissionId::M2_6 || !g_ready) {
    g_state = PREP;
    notice("Not available", "missions need a profile", 2500);
    return;
  }
  g_index = (uint8_t)(missionId - (uint8_t)mission::MissionId::M2_1);
  const MissionRunner::BeginResult b = g_runner.startAttempt(id, millis());
  Serial.printf("[Magic] start %s: %d\n", adv2::info(g_index).id, (int)b);
  g_state = PREP;
  switch (b) {
    case MissionRunner::BeginResult::OK: g_until = millis() + 2500; break;
    case MissionRunner::BeginResult::LOCKED: notice("Locked", "finish earlier missions", 2500); break;
    case MissionRunner::BeginResult::NO_PROFILE: notice("Who's playing?", "select a profile", 2500); break;
    case MissionRunner::BeginResult::BUSY: notice("Wait", "still saving", 2000); break;
    default: notice("Oops", "can't load progress", 2500); break;
  }
}

void end() {
  if (g_state == OFF) return;
  if (g_state == RUN) motion.stop();
  if (g_runner.phase() == Phase::PREPARING || g_runner.phase() == Phase::RUNNING) g_runner.cancel(millis());
  lights.off();
  g_state = OFF;
  Serial.println("[Magic] Card Magic off");
}

void service() {
  if (g_state == OFF && g_runner.phase() == Phase::EVALUATING) g_runner.step(millis(), mission::Observation());
}

void onCard(int8_t ev) {
  if (g_state == ASK) {  // 2.4: GO fed again = guessed right, same as a pat; other cards don't answer
    if (ev == cards::CARD_GO && queue(CardEvent::Kind::ANSWER, 0, true)) g_state = BUILD;
    return;
  }
  if (g_state != BUILD) return;  // cards count only while building
  if (ev == cards::CARD_GO) {
    go();
    return;
  }
  if (ev == cards::CARD_STOP) return;  // STOP has no role in missions (decision 2026-12-21)
  if (ev == cards::CARD_OOPS) {
    queue(CardEvent::Kind::OOPS);
    return;
  }
  if (ev == cards::CARD_CLEAR) {
    queue(CardEvent::Kind::CLEAR);
    return;
  }
  if (ev >= cards::CARD_FORWARD && ev <= cards::CARD_HAPPY) {
    queue(CardEvent::Kind::ADD, (uint8_t)ev);
    return;
  }
  flash("Try again", ev == cards::INVALID ? "card not read" : "not for this game", sfx::ERROR, 1500);
}

void tick(uint32_t dtMs) {
  if (g_state == OFF) return;
  const uint32_t now = millis();
  const SensorState& s = sensors.state();

  const bool touch = s.touch[0];
  if (!touch) g_ignoreTouch = false;
  const bool touchPress = touch && !g_prevTouch && !g_ignoreTouch;
  const bool a = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  const bool b = remote.button(REMOTE_BTN_B);
  const bool aPress = a && !g_prevA && !b;
  const bool bPress = b && !g_prevB && !a;
  g_prevTouch = touch;
  g_prevA = a;
  g_prevB = b;

  switch (g_state) {
    case NOTICE:
      if ((int32_t)(now - g_until) >= 0) g_leave = true;
      return;  // no attempt to step
    case PREP:
      if (bPress) {
        g_runner.cancel(now);
        g_leave = true;
        return;
      }
      break;
    case BUILD:
      if (bPress) {  // leave: the stars earned so far are saved first (none: just leave)
        if (queue(CardEvent::Kind::LEAVE)) g_leaving = true;  // (busy this tick: press again)
      } else if (aPress || touchPress) {
        go();
      } else if (g_redraw && (int32_t)(now - g_until) >= 0) {
        g_redraw = false;
        lights.off();
        drawBuild();
      }
      break;
    case RUN: {
      // Safety: remote A + B held, or lifted / tilted while the wheels drive (as for Blocks programs)
      g_abMs = (a && b) ? g_abMs + dtMs : 0;
      const bool driving = fabsf(motion.outLeft()) > 5.0f || fabsf(motion.outRight()) > 5.0f;
      const bool tilted = s.imuOk && (fabsf(s.pitch) > LIFT_STOP_DEG || fabsf(s.roll) > LIFT_STOP_DEG || s.accelZ < -0.3f);
      g_liftMs = (driving && tilted) ? g_liftMs + dtMs : 0;
      if (g_liftMs >= LIFT_STOP_MS) endRun("Put me down");
      else if (g_abMs >= REMOTE_STOP_HOLD_MS) endRun("Stopped");
      else if (touchPress || bPress) endRun(nullptr);  // the child stops it
      else runTick(now);
      break;
    }
    case ASK:  // 2.4: pat, remote A or the GO card (onCard) = guessed right; no answer in time (or B) = not this time
      if (touchPress || aPress) {
        queue(CardEvent::Kind::ANSWER, 0, true);
        g_state = BUILD;
      } else if (bPress || (int32_t)(now - g_until) >= 0) {
        queue(CardEvent::Kind::ANSWER, 0, false);
        g_state = BUILD;
      }
      break;
    case DONE:
    case OFF:
      break;
  }
  stepRunner(now);
  if (g_state == RUN && g_runner.phase() != Phase::RUNNING) motion.stop();  // cancelled under us
}

}  // namespace cardmagic
