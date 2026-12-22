#include "card_magic.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../games/missions/adventure2.h"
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
#include "storage.h"
#include "vm/opcodes_gen.h"

namespace cardmagic {

namespace en = elx::enums;

enum State : uint8_t { OFF, LIST, INTRO, BUILD, RUN, ASK, RESULT };
static State g_state = OFF;
static bool g_leave = false;

// ---- saved best stars (per robot until child profiles exist; replaced by P3 storage)
struct Saved {
  uint8_t magic = 0xA2;
  uint8_t version = 1;
  uint8_t best[adv2::kMissions] = {};
};
static const char* const kPath = "/adv2.bin";
static Saved g_saved;
static bool g_loaded = false;

static void load() {
  if (g_loaded) return;
  g_loaded = true;
  Saved s;
  if (storage::loadBlob(kPath, &s, sizeof s) && s.magic == 0xA2 && s.version == 1) {
    for (uint8_t& b : s.best)
      if (b > 3) b = 0;
    g_saved = s;
  }
}

// Saves a better result first; RAM changes only after the write worked (old data kept on failure).
static bool saveBest(uint8_t mission, uint8_t stars) {
  if (mission >= adv2::kMissions || stars <= g_saved.best[mission]) return true;
  Saved s = g_saved;
  s.best[mission] = stars;
  if (!storage::saveBlob(kPath, &s, sizeof s)) return false;
  g_saved = s;
  return true;
}

uint8_t bestStars(uint8_t mission) {
  load();
  return mission < adv2::kMissions ? g_saved.best[mission] : 0;
}

// ---- input (fresh presses only; anything held when a screen opens doesn't count)
static bool g_prevTouch = true, g_ignoreTouch = true, g_longFired = false;
static bool g_prevA = true, g_prevB = true;
static int8_t g_lastJoy = 0;
static uint32_t g_abMs = 0, g_liftMs = 0;

static void resetInput() {
  g_prevTouch = g_ignoreTouch = sensors.state().touch[0];
  g_prevA = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  g_prevB = remote.button(REMOTE_BTN_B);
  g_lastJoy = 0;
  g_longFired = false;
}

// ---- screens
static uint8_t g_sel = 0;
static adv2::Session g_session;
static uint32_t g_until = 0;     // INTRO / ASK / RESULT end, or a short message's end in BUILD
static bool g_redraw = false;
static char g_labels[adv2::kMissions][28];
static const char* g_labelPtrs[adv2::kMissions];

static void drawList() {
  for (uint8_t m = 0; m < adv2::kMissions; ++m) {
    const adv2::MissionInfo& mi = adv2::info(m);
    snprintf(g_labels[m], sizeof g_labels[m], "%s %s %.*s", mi.id, mi.title, (int)g_saved.best[m], "***");
    g_labelPtrs[m] = g_labels[m];
  }
  face.menu("Card Magic", g_labelPtrs, adv2::kMissions, g_sel, "tap:next hold:pick");
}

static void drawBuild() {
  const adv2::MissionInfo& mi = adv2::info(g_session.mission());
  char big[24], small[32];
  if (!mi.childProgram) {
    face.message(mi.title, "place guess, then GO");
    return;
  }
  const uint8_t n = g_session.count();
  if (n == 0) {
    face.message(mi.title, "on 14 facing up: cards");
    return;
  }
  snprintf(big, sizeof big, "%u/%u %s", (unsigned)n, (unsigned)adv2::kMaxSteps, adv2::stepName(g_session.steps()[n - 1]));
  snprintf(small, sizeof small, "%s - GO to run", mi.goal);
  face.message(big, small);
}

static void flash(const char* big, const char* small, uint8_t fx, uint32_t ms) {  // then back to BUILD
  face.message(big, small);
  sound.playEffect(fx);
  g_until = millis() + ms;
  g_redraw = true;
}

static void toList() {
  g_state = LIST;
  g_redraw = false;
  lights.off();
  drawList();
}

static void choose(uint8_t m) {
  g_session.begin(m);
  const adv2::MissionInfo& mi = adv2::info(m);
  Serial.printf("[Magic] mission %s %s (best %u)\n", mi.id, mi.title, (unsigned)g_saved.best[m]);
  char big[24];
  snprintf(big, sizeof big, "%s %s", mi.id, mi.title);
  face.message(big, mi.goal);
  sound.playEffect(sfx::LEVELUP);
  g_state = INTRO;
  g_until = millis() + 2500;
}

// ---- running a program: one step at a time, grid steps and gyro turns through Motion
enum Phase : uint8_t { START_STEP, WAIT_MOTION, WAIT_TIME, PAUSE };
static uint8_t g_prog[adv2::kMaxSteps];
static uint8_t g_len = 0, g_idx = 0;
static Phase g_phase = START_STEP;
static uint32_t g_token = 0, g_waitUntil = 0;
static grid::Nav g_nav;
static adv2::RunReport g_rep;
static float g_mmps = 0, g_trim = 0;
static uint8_t g_pct = GRID_SPEED_DEFAULT;

static void showResult(const adv2::Verdict& v);

static void finishRun(bool stopped, const char* why) {
  motion.stop();
  lights.off();
  Serial.printf("[Magic] run %s: %u/%u steps, square %u%s\n", stopped ? "stopped" : "ended", (unsigned)g_rep.done,
                (unsigned)g_rep.count, (unsigned)g_nav.square, g_rep.offMat ? " (off the mat)" : "");
  adv2::Verdict v = g_session.finish(g_rep);
  if (why) {  // safety stop: its own message, no score
    face.message(why, "put me back on 14");
    sound.playEffect(sfx::ERROR);
    g_state = RESULT;
    g_until = millis() + 3000;
    return;
  }
  if (v.askGuess) {
    face.message(v.big, v.small);
    sound.playEffect(sfx::BEEP);
    g_state = ASK;
    g_until = millis() + 8000;
    resetInput();
    return;
  }
  showResult(v);
}

static void showResult(const adv2::Verdict& v) {
  char small[40];
  bool saved = true;
  if (v.win) saved = saveBest(g_session.mission(), v.stars);  // saved before the celebration
  if (!saved) snprintf(small, sizeof small, "stars not saved!");
  else if (v.win) snprintf(small, sizeof small, "%.*s %s", (int)v.stars, "***", v.small);
  else snprintf(small, sizeof small, "%s", v.small);
  face.message(v.big, small);
  if (v.win) {
    if (v.stars >= 3) {
      sound.playMelody(3);  // victory
      lights.effect(en::effect::RAINBOW, 0);
    } else {
      sound.playEffect(sfx::LEVELUP);
      lights.effect(en::effect::PULSE, 0x00FF40);
    }
  } else {
    sound.playEffect(sfx::SAD);
  }
  Serial.printf("[Magic] %s: %s %s, stars %u (best %u%s)\n", adv2::info(g_session.mission()).id, v.big, v.small,
                (unsigned)v.stars, (unsigned)g_saved.best[g_session.mission()], saved ? "" : ", SAVE FAILED");
  g_state = RESULT;
  g_until = millis() + 3500;
}

static void go() {
  g_len = g_session.program(g_prog);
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
  g_rep = adv2::RunReport();
  g_rep.count = g_len;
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
        finishRun(false, nullptr);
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
            finishRun(false, nullptr);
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
          finishRun(true, nullptr);
          return;
        }
        g_nav.forward();
        if (g_rep.pathLen < adv2::kMaxPath) g_rep.path[g_rep.pathLen++] = g_nav.square;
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

// ---- public
bool active() { return g_state != OFF; }

bool takeLeave() {
  const bool r = g_leave;
  g_leave = false;
  return r;
}

void start() {
  load();
  Serial.println("[Magic] Card Magic on");
  g_leave = false;
  resetInput();
  lights.off();
  toList();
  sound.playEffect(sfx::LEVELUP);
}

void end() {
  if (g_state == OFF) return;
  if (g_state == RUN) motion.stop();
  lights.off();
  g_state = OFF;
  Serial.println("[Magic] Card Magic off");
}

void onCard(int8_t ev) {
  if (g_state == OFF || g_state == RUN || g_state == ASK || g_state == INTRO) return;  // ignored while busy
  if (g_state == LIST) {
    flash("Pick a mission", "joystick, then A", sfx::BEEP, 1500);
    return;
  }
  g_state = BUILD;  // a card during RESULT: back to building
  if (ev == cards::CARD_START) {  // GO
    go();
    return;
  }
  if (ev == cards::CARD_OOPS) {
    const uint8_t n = g_session.count();
    if (n && g_session.oops()) {
      char small[24];
      snprintf(small, sizeof small, "removed %s", adv2::stepName(g_session.steps()[n - 1]));
      flash("Oops!", small, sfx::BEEP, 1200);
    } else {
      flash("Oops?", "no cards yet", sfx::ERROR, 1200);
    }
    return;
  }
  if (ev == cards::CARD_CLEAR || ev == cards::CARD_STOP) {
    g_session.clear();
    flash("Cleared", "start again", sfx::SAD, 1200);
    return;
  }
  if (ev >= cards::CARD_FORWARD && ev <= cards::CARD_HAPPY) {
    switch (g_session.add((uint8_t)ev)) {
      case adv2::ADDED:
        Serial.printf("[Magic] card %u: %s\n", (unsigned)g_session.count(), adv2::stepName((uint8_t)ev));
        g_redraw = false;
        drawBuild();
        sound.playEffect(sfx::BEEP);
        break;
      case adv2::FULL: flash("Full!", "5 cards max", sfx::ERROR, 1500); break;
      case adv2::NOT_ALLOWED: flash("Not on the grid", "no Back here", sfx::ERROR, 1500); break;
      case adv2::NOT_NOW: flash("Secret mission", "just use GO", sfx::BEEP, 1500); break;
    }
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
  const bool touchTap = !touch && g_prevTouch && !g_ignoreTouch && !g_longFired;  // released, short
  bool touchLong = false;
  if (touch && !g_ignoreTouch && !g_longFired && s.touchHeldMs[0] >= TOUCH_LONGPRESS_MS) {
    g_longFired = true;
    touchLong = true;
  }
  if (!touch) g_longFired = false;
  const bool a = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  const bool b = remote.button(REMOTE_BTN_B);
  const bool aPress = a && !g_prevA && !b;
  const bool bPress = b && !g_prevB && !a;
  const int8_t jy = remote.joyY();
  const int8_t dir = jy > 60 ? 1 : (jy < -60 ? -1 : 0);
  const bool joyMove = dir != g_lastJoy && dir != 0;
  g_lastJoy = dir;
  g_prevTouch = touch;
  g_prevA = a;
  g_prevB = b;

  switch (g_state) {
    case LIST:
      if (bPress) {
        g_leave = true;
        return;
      }
      if (joyMove) {
        g_sel = (uint8_t)((g_sel + adv2::kMissions + (dir > 0 ? -1 : 1)) % adv2::kMissions);
        drawList();
      } else if (touchTap) {
        g_sel = (uint8_t)((g_sel + 1) % adv2::kMissions);
        drawList();
        sound.playEffect(sfx::BEEP);
      }
      if (aPress || touchLong) {
        g_ignoreTouch = touch;  // the hold that chose it doesn't also run
        choose(g_sel);
      }
      if (g_redraw && (int32_t)(now - g_until) >= 0) {
        g_redraw = false;
        drawList();
      }
      return;

    case INTRO:
      if (bPress) {
        toList();
        return;
      }
      if ((int32_t)(now - g_until) >= 0) {
        g_state = BUILD;
        drawBuild();
      }
      return;

    case RESULT:
    case BUILD:
      if (bPress) {
        toList();
        return;
      }
      if (g_state == RESULT && (int32_t)(now - g_until) >= 0) {
        g_state = BUILD;
        lights.off();
        drawBuild();
      }
      if (aPress || touchPress) {
        g_state = BUILD;
        go();
        return;
      }
      if (g_state == BUILD && g_redraw && (int32_t)(now - g_until) >= 0) {
        g_redraw = false;
        drawBuild();
      }
      return;

    case RUN: {
      // Safety: remote A + B held, or lifted / tilted while the wheels drive (as for Blocks programs)
      g_abMs = (a && b) ? g_abMs + dtMs : 0;
      const bool driving = fabsf(motion.outLeft()) > 5.0f || fabsf(motion.outRight()) > 5.0f;
      const bool tilted = s.imuOk && (fabsf(s.pitch) > LIFT_STOP_DEG || fabsf(s.roll) > LIFT_STOP_DEG || s.accelZ < -0.3f);
      g_liftMs = (driving && tilted) ? g_liftMs + dtMs : 0;
      if (g_liftMs >= LIFT_STOP_MS) {
        finishRun(true, "Put me down");
        return;
      }
      if (g_abMs >= REMOTE_STOP_HOLD_MS) {
        finishRun(true, "Stopped");
        return;
      }
      if (touchPress || bPress) {  // the child stops it
        finishRun(true, nullptr);
        return;
      }
      runTick(now);
      return;
    }

    case ASK:  // 2.4: pat = guessed right; no pat in 8 s = not this time
      if (touchPress || aPress) {
        showResult(g_session.answer(true));
      } else if (bPress || (int32_t)(now - g_until) >= 0) {
        showResult(g_session.answer(false));
      }
      return;

    case OFF:
      return;
  }
}

}  // namespace cardmagic
