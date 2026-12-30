#include "bat_ears.h"

#include <math.h>
#include <stdio.h>

#include "../games/missions/MissionRunner.h"
#include "../games/missions/adventure3/Adventure3Config.h"
#include "blocks_config.h"
#include "face.h"
#include "lights.h"
#include "motion.h"
#include "platform.h"
#include "remote_link.h"
#include "sensor_hub.h"
#include "sound.h"
#include "vm/opcodes_gen.h"

namespace batears {

namespace en = elx::enums;
namespace mcfg = mission::cfg;
using mission::FeedbackKind;
using mission::MissionId;
using mission::MissionRunner;
using mission::Phase;
using mission::RuleAction;
using mission::SenseEvent;

// ---- the five missions
struct Info {
  const char* id;
  const char* title;
  const char* goal;
};
static const Info kInfo[5] = {
    {"3.1", "Peekaboo!", "hand in front of me"},
    {"3.2", "Freeze!", "hand = red light"},
    {"3.3", "Teach me to Stop", "IF thing THEN stop"},
    {"3.4", "Silly Rules", "what should I do?"},
    {"3.5", "Treasure Guard", "toy behind me"},
};
static const char* actionName(uint8_t a) {  // by RuleAction
  static const char* const kName[] = {"-", "STOP", "BEEP", "FACE", "SPIN", "BACK", "HAPPY", "GO"};
  return kName[a <= mission::RULE_ACTION_MAX ? a : 0];
}
static const char* actionName(RuleAction a) { return actionName((uint8_t)a); }

// The picker's commands per mission, in the Star Guide's order.
static const RuleAction kTeach[] = {RuleAction::STOP, RuleAction::BACK, RuleAction::HAPPY,
                                    RuleAction::BEEP, RuleAction::FACE, RuleAction::SPIN};
static const RuleAction kStory[] = {RuleAction::STOP, RuleAction::BACK, RuleAction::HAPPY, RuleAction::BEEP,
                                    RuleAction::FACE, RuleAction::SPIN, RuleAction::GO};
static const RuleAction kGuard[] = {RuleAction::STOP, RuleAction::BEEP, RuleAction::FACE, RuleAction::SPIN};

static const char* const kScene[mission::SCENE_COUNT] = {"A monster!", "Rock ahead", "A friend!", "Sleepy cat", "Clear road"};

enum State : uint8_t { OFF, NOTICE, PREP, INVITE, PLAY, WAIT, PICK, RUN, SHOW, ASK, DONE };  // INVITE: 3.3-3.5, waiting for the app; SHOW: 3.4, the scene's result
static State g_state = OFF;
static bool g_leave = false;
static bool g_ready = false;  // ports given: missions can run
static MissionRunner g_runner;
static uint8_t g_index = 0;   // 0..4 = 3.1..3.5
static bool g_leaving = false;

static bool isRules() { return g_index >= 2; }
static bool isStory() { return g_index == 3; }
static bool isGuard() { return g_index == 4; }

// ---- 3.3-3.5 in the app (contracts/product/MISSION_RULES.md): the app is a second set of buttons and a
// second screen. The game below is the same whoever plays.
using mission::RuleInput;
using mission::RuleMissionView;
using mission::RuleNote;
using mission::RulePhase;
using mission::RulePlayer;
using mission::RuleWait;
static bool g_appUp = false;          // an app that plays these missions has said hello
static RulePlayer g_player = RulePlayer::NONE;
static uint32_t g_attempt = 0;        // the attempt the app hears about; 0 = none
static RuleMissionView g_told;        // the state it was told last
static RuleNote g_note = RuleNote::NONE;
static RuleWait g_wait = RuleWait::NONE;
static uint8_t g_count = 0, g_stars = 0;
static bool g_saved = false;          // the result is stored (CELEBRATE)
static bool appPlays() { return g_player == RulePlayer::APP; }
static void note(RuleNote n) {  // a star is not hidden by the result it came with
  if (g_note != RuleNote::STAR_EARNED && g_note != RuleNote::STAR_LATER) g_note = n;
}

// One event per control tick goes into the next observation.
static SenseEvent g_pending;
static bool g_hasPending = false;
static bool queue(SenseEvent::Kind k, RuleAction a = RuleAction::NONE, bool yes = false, bool performed = true) {
  if (g_hasPending) return false;
  g_pending = SenseEvent();
  g_pending.kind = k;
  g_pending.action = a;
  g_pending.yes = yes;
  g_pending.performed = performed;
  g_hasPending = true;
  return true;
}

// ---- input (fresh presses only)
static bool g_prevTouch = true, g_ignoreTouch = true, g_prevA = true, g_prevB = true, g_joyLatch = true;
static uint32_t g_abMs = 0, g_liftMs = 0;
static uint32_t g_takeMs = 0;  // the app plays: A held this long in the picker
static void resetInput() {
  g_prevTouch = g_ignoreTouch = sensors.state().touch[0];
  g_prevA = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  g_prevB = remote.button(REMOTE_BTN_B);
  g_joyLatch = true;
}

// ---- ELXIE's own behaviour (state)
static bool g_holding = false;    // stopped because something is (or was) in front
static bool g_red = false;        // 3.2: frozen for a hand (the red light)
static bool g_armed = true;       // the rule may fire (the last thing has gone)
static bool g_farPending = false;
static uint32_t g_farSince = 0, g_resumeAt = 0, g_rollSince = 0, g_legEnd = 0;
static bool g_fwd = true;
static bool g_inAction = false;   // a spin, a roll back or (3.4) a show is running
static uint32_t g_actionToken = 0;
static uint32_t g_actionUntil = 0;   // 3.4: standing still, showing the action, until then
static bool g_firePending = false;   // a RULE_FIRED report waits for the queue
static bool g_firePerformed = true;  // ... and whether its action was carried out
static bool g_spinBlocked = false;   // the cliff guard held the wheels during it

// ---- screens: a base screen per state, and short messages over it
static char g_status[24] = "";  // the base screen's big line in PLAY / RUN
static uint32_t g_until = 0;    // a message's end (then the base screen again); NOTICE / ASK / DONE end
static bool g_overlay = false;
static uint8_t g_intro = 0;     // PREP: intro screen shown
static bool g_inviteApp = false;  // INVITE: an app was there to answer
static uint32_t g_guardSince = 0;
static uint32_t g_lastSecond = 0;

static RuleAction g_pick = RuleAction::STOP;  // the rule picker's action
static RuleAction g_rule = RuleAction::NONE;  // the rule that runs (accepted by the mission)
static bool g_ruleSent = false;               // waiting for RULE_OK / RULE_REFUSED
static uint8_t g_scene = 0;                    // 3.4: the mission's scene now (mission::Scene)
static bool g_newIdea = false;                // 3.4: the same scene again, for another idea
static bool g_askNext = false;                // 3.4: the question comes after the result screen
static bool clearRoad() { return isStory() && g_scene == (uint8_t)mission::Scene::CLEAR_ROAD; }

static RuleAction nextPick(int8_t step) {
  const RuleAction* list = isStory() ? kStory : isGuard() ? kGuard : kTeach;
  const int8_t n = isStory() ? sizeof kStory / sizeof *kStory : isGuard() ? sizeof kGuard / sizeof *kGuard : sizeof kTeach / sizeof *kTeach;
  int8_t i = 0;
  while (i < n - 1 && list[i] != g_pick) i++;
  return list[(i + n + step) % n];
}

static void drawBase() {
  char big[24], small[32];
  switch (g_state) {
    case PLAY:
      if (g_index == 0) face.message(g_status[0] ? g_status : "Peekaboo!", kInfo[0].goal);
      else if (g_red) face.message("Freeze!", g_status[0] ? g_status : "red light");
      else face.message("Green light", g_status[0] ? g_status : "hand in front = freeze");
      break;
    case PICK:
      if (appPlays()) {
        face.message(isStory() ? kScene[g_scene] : "Look at the app", "make a rule there");
        break;
      }
      snprintf(small, sizeof small, "%s - A: send", isStory() ? kScene[g_scene] : "IF thing");
      snprintf(big, sizeof big, "< %s >", actionName(g_pick));
      face.message(big, small);
      break;
    case RUN:
      if (isGuard()) {
        const uint32_t s = (millis() - g_guardSince) / 1000;
        snprintf(big, sizeof big, "Guard %u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
        snprintf(small, sizeof small, "%s THEN %s", g_status[0] ? g_status : "on guard", actionName(g_rule));
        face.message(big, small);
      } else if (isStory()) {
        snprintf(small, sizeof small, "%s: %s", clearRoad() ? "keep it clear" : "act it out", actionName(g_rule));
        face.message(kScene[g_scene], small);
      } else {
        snprintf(small, sizeof small, "IF thing THEN %s", actionName(g_rule));
        face.message(g_status[0] ? g_status : "Rolling...", small);
      }
      break;
    default:
      break;
  }
}

static void flash(const char* big, const char* small, uint8_t fx, uint32_t ms) {  // then the base screen
  face.message(big, small);
  if (fx) sound.playEffect(fx);
  g_until = millis() + ms;
  g_overlay = true;
}

static void showFace(uint8_t expr, uint8_t fx, uint32_t ms) {
  face.show(expr);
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


static void resetBehaviour() {
  g_holding = g_red = g_farPending = g_inAction = g_firePending = g_spinBlocked = false;
  g_armed = true;
  g_resumeAt = 0;
  g_fwd = true;
}

static void roll(uint32_t now) {  // drive forward slowly (or start the Freeze! shuffle)
  g_rollSince = now;
  g_holding = g_red = false;
  g_resumeAt = 0;
  bool forward = true;
  if (g_index == 1) {  // Freeze!: forward, back, forward ... so ELXIE stays in place
    forward = g_fwd;
    g_fwd = !g_fwd;
    g_legEnd = now + BAT_SHUFFLE_MS;
    lights.setAll(0x00C000);  // green light
    if (!g_overlay) drawBase();
  }
  if (!isGuard()) motion.drive(forward, BAT_ROLL_PCT);
}

static void toWait(const char* big, const char* small, uint8_t fx, RuleWait why) {
  motion.stop();
  g_wait = why;
  if (g_inAction) queue(SenseEvent::Kind::RULE_FIRED, g_rule, false, false);  // a move cut short: no count
  g_inAction = false;
  face.message(big, small);
  if (fx) sound.playEffect(fx);
  g_overlay = false;
  g_state = WAIT;
}

static void enterPlayOrRun(uint32_t now) {  // start (or go on with) the behaviour
  resetBehaviour();
  g_overlay = false;
  if (isRules()) {
    g_state = RUN;
    if (isGuard()) {
      motion.stop();
      g_count = 0;
      g_status[0] = 0;  // a new guard counts from 0; 3.3 and 3.4 keep their count
      g_guardSince = now;
      lights.effect(en::effect::PULSE, 0x0040FF);
    } else {
      lights.off();
    }
  } else {
    g_state = PLAY;
    lights.off();
  }
  g_holding = true;  // wait until nothing is in front, then roll
  g_armed = false;   // and a rule fires only for something that comes in after that
  drawBase();
}

static void openPicker() {
  motion.stop();
  lights.off();
  resetBehaviour();
  g_ruleSent = false;
  g_overlay = false;
  g_state = PICK;
  drawBase();
}

static void openScene() {  // 3.4: show the scene, then the picker
  g_pick = RuleAction::STOP;
  openPicker();
  flash(kScene[g_scene], g_newIdea ? "another idea?" : "what should I do?", sfx::BEEP, BAT_RESULT_MS);
}

static void openAsk() {
  motion.stop();
  g_inAction = false;
  face.message(g_index == 0 ? "2 different things?" : isStory() ? "Another idea?" : "A different thing?", "pat = yes  B = no");
  sound.playEffect(sfx::BEEP);
  g_state = ASK;
  g_until = millis() + BAT_ASK_MS;
  resetInput();
}

static void doAction(RuleAction a) {  // the rule's THEN part
  Serial.printf("[BatEars] rule fired: %s\n", actionName(a));
  // 3.4: ELXIE stands still to show it, then the scene is judged. (GO is judged at once.)
  const bool show = isStory() && (a == RuleAction::STOP || a == RuleAction::BEEP || a == RuleAction::FACE || a == RuleAction::HAPPY);
  g_firePending = a != RuleAction::SPIN && a != RuleAction::BACK && !show;  // these are reported when they have finished
  g_actionUntil = millis();
  g_firePerformed = true;
  g_spinBlocked = false;
  if (isGuard()) {
    switch (a) {
      case RuleAction::STOP:
        lights.effect(en::effect::BLINK, 0xFF0000);
        flash("STOP!", "my treasure!", sfx::ALARM, 1500);
        break;
      case RuleAction::BEEP:
        lights.effect(en::effect::POLICE, 0);
        sound.playEffect(sfx::ALARM);
        break;
      case RuleAction::FACE:
        showFace(en::face::ANGRY, sfx::ANGRY, 1500);
        break;
      case RuleAction::SPIN:
        g_actionToken = motion.turn(true, 360);
        g_inAction = true;
        break;
      default:
        break;
    }
    return;
  }
  if (show) {
    motion.stop();
    g_actionToken = 0;
    g_actionUntil = millis() + BAT_SHOW_MS;
    g_inAction = true;
  }
  switch (a) {
    case RuleAction::STOP:
      motion.stop();
      g_holding = true;
      g_resumeAt = 0;
      showFace(en::face::SURPRISED, sfx::BEEP, 1200);
      break;
    case RuleAction::BEEP:
      sound.playEffect(sfx::BEEP);
      break;
    case RuleAction::FACE:
      showFace(en::face::SURPRISED, 0, 1200);
      break;
    case RuleAction::SPIN:
      g_actionToken = motion.turn(true, 180);  // turn away, then roll on
      g_inAction = true;
      break;
    case RuleAction::BACK:
      g_actionToken = motion.driveTimed(false, BAT_ROLL_PCT, BAT_BACK_MS / 1000.0f);
      g_inAction = true;
      break;
    case RuleAction::HAPPY:  // a show while it rolls on
      showFace(en::face::HAPPY, sfx::HAPPY, 1500);
      lights.effect(en::effect::RAINBOW, 0);
      break;
    case RuleAction::GO:  // just roll on
    default:
      break;
  }
}

static void behave(uint32_t now) {
  const SensorState& s = sensors.state();
  const float d = s.distanceCm;
  const bool near = d <= mcfg::SEE_CM;
  const bool far = d > mcfg::SEE_CLEAR_CM;
  if (far) {
    if (!g_farPending) {
      g_farPending = true;
      g_farSince = now;
    }
  } else {
    g_farPending = false;
  }
  const bool clear = g_farPending && now - g_farSince >= mcfg::SEE_CLEAR_HOLD_MS;

  // Safety first: never closer than BAT_SAFETY_CM going forward, whatever the rule is.
  const bool forward = motion.outLeft() > 0.5f || motion.outRight() > 0.5f;
  if (!isGuard() && !g_inAction && !g_holding && forward && d <= BAT_SAFETY_CM) {
    // Interrupted motion never resumes by itself: the child goes on with a tap or A.
    Serial.println("[BatEars] safety stop");
    toWait("Too close!", "tap or A: go on", sfx::ERROR, RuleWait::TOO_CLOSE);
    return;
  }

  if (g_firePending && queue(SenseEvent::Kind::RULE_FIRED, g_rule, false, g_firePerformed)) g_firePending = false;

  if (g_inAction) {
    if (!motion.done(g_actionToken)) {  // a spin or a roll back
      if (motion.guardActive()) g_spinBlocked = true;
      return;
    }
    if (motion.guardActive() && (g_rule == RuleAction::SPIN || g_rule == RuleAction::BACK)) g_spinBlocked = true;
    if ((int32_t)(now - g_actionUntil) < 0) return;
    g_inAction = false;
    g_firePending = true;
    g_firePerformed = !g_spinBlocked;
    if (g_spinBlocked) flash(g_rule == RuleAction::BACK ? "Can't go back" : "Can't spin", "edge in the way", sfx::ERROR, 1500);
    if (g_firePending && queue(SenseEvent::Kind::RULE_FIRED, g_rule, false, g_firePerformed)) g_firePending = false;
    if (g_rule == RuleAction::BACK || isStory()) {  // the thing is still there: roll on once it has gone
      g_holding = true;
      g_resumeAt = 0;
    } else if (!isGuard()) {
      roll(now);
    }
    return;
  }

  if (clearRoad()) {  // 3.4: the action comes when the road has been clear for a while
    if (!g_holding && near) {
      motion.stop();
      g_holding = true;
      g_resumeAt = 0;
      note(RuleNote::KEEP_CLEAR);
      flash("Clear road!", "keep the way empty", sfx::BEEP, 1500);
    } else if (!g_holding && now - g_rollSince >= mcfg::CLEAR_ROAD_MS) {
      g_rollSince = now;
      doAction(g_rule);
      if (g_firePending && queue(SenseEvent::Kind::RULE_FIRED, g_rule, false, g_firePerformed)) g_firePending = false;
    }
    if (g_inAction) return;
  } else if (isRules()) {
    if (clear) g_armed = true;
    if (g_armed && near) {
      g_armed = false;
      g_rollSince = now;
      doAction(g_rule);
      if (g_firePending && queue(SenseEvent::Kind::RULE_FIRED, g_rule, false, g_firePerformed)) g_firePending = false;
    }
    if (g_inAction) return;
  } else if (!g_holding && near) {  // 3.1 / 3.2: stop for it
    motion.stop();
    g_holding = true;
    g_resumeAt = 0;
    if (g_index == 0) {
      showFace(en::face::SURPRISED, sfx::SCARED, 1200);
    } else {
      g_red = true;
      lights.setAll(0xFF0000);  // red light
      flash("Freeze!", "red light", sfx::BEEP, 800);
    }
  }

  if (isGuard()) return;  // the guard stands still

  if (g_holding) {  // roll on a moment after the thing has gone
    if (!clear) {
      g_resumeAt = 0;
    } else if (!g_resumeAt) {
      g_resumeAt = now + BAT_RESUME_MS;
    } else if ((int32_t)(now - g_resumeAt) >= 0) {
      roll(now);
    }
    return;
  }
  if (g_index == 1) {  // Freeze! shuffle: forward, back, forward ... stays in place
    if ((int32_t)(now - g_legEnd) >= 0) roll(now);
    return;
  }
  if (now - g_rollSince >= BAT_ROLL_MAX_MS) toWait("Anybody there?", "tap or A: roll again", sfx::SLEEPY, RuleWait::NOBODY_THERE);
}

static void showHint() {
  if (appPlays() && g_state == PICK) {
    flash("Look at the app", "make a rule there", sfx::BEEP, 2500);
    return;
  }
  switch (g_index) {
    case 0: flash("Peekaboo?", "hand in front of me", sfx::BEEP, 2500); break;
    case 1: flash("Red light?", "hand in front = freeze", sfx::BEEP, 2500); break;
    case 2: flash("Make a rule", "THEN STOP, then A", sfx::BEEP, 2500); break;
    case 3: flash(kScene[g_scene], "pick THEN, then A", sfx::BEEP, 2500); break;
    default: flash("Make a rule", "pick THEN, then A", sfx::BEEP, 2500); break;
  }
}

// ---- the mission engine: one step per control tick, feedback shown here
static void stepRunner(uint32_t now) {
  const SensorState& s = sensors.state();
  mission::Observation obs;
  obs.leftOut = (int16_t)lroundf(motion.outLeft() * 2.55f);
  obs.rightOut = (int16_t)lroundf(motion.outRight() * 2.55f);
  obs.distanceCm = s.distanceCm >= US_MAX_CM ? (int16_t)-1 : (int16_t)(s.distanceCm < 1.0f ? 1 : lroundf(s.distanceCm));
  obs.touch = s.touch[0];
  obs.selfDriving = g_state == PLAY || g_state == RUN;
  if (g_hasPending) {
    obs.sense = g_pending;
    g_hasPending = false;
  }
  const mission::StepResult r = g_runner.step(now, obs);

  bool ask = false, redraw = false;
  for (uint8_t i = 0; i < r.feedbackCount; ++i) {
    const mission::Feedback& f = r.feedback[i];
    char small[32];
    switch (f.kind) {
      case FeedbackKind::INVITE: {
        char big[24];
        snprintf(big, sizeof big, "%s %s", kInfo[g_index].id, kInfo[g_index].title);
        face.message(big, kInfo[g_index].goal);
        sound.playEffect(sfx::LEVELUP);
        g_until = now + 2500;
        g_intro = 0;
        break;
      }
      case FeedbackKind::SENSE_SEEN:
        snprintf(g_status, sizeof g_status, "Peekaboo! %u/%u", (unsigned)f.arg, (unsigned)mcfg::PEEKABOO_WIN);
        Serial.printf("[BatEars] peekaboo %u\n", (unsigned)f.arg);
        redraw = true;
        lights.effect(en::effect::PULSE, 0xFFC000);
        break;
      case FeedbackKind::SENSE_TOO_CLOSE:
        flash("Too close!", "show me from further", sfx::SAD, 1500);
        Serial.println("[BatEars] seen too close (too late to stop)");
        break;
      case FeedbackKind::FREEZE_OK:
        snprintf(g_status, sizeof g_status, "Round %u/%u ok", (unsigned)f.arg, (unsigned)mcfg::FREEZE_ROUNDS);
        sound.playEffect(sfx::HAPPY);
        Serial.printf("[BatEars] %s\n", g_status);
        redraw = true;
        break;
      case FeedbackKind::FREEZE_MISS:
        snprintf(g_status, sizeof g_status, "Round %u/%u missed", (unsigned)f.arg, (unsigned)mcfg::FREEZE_ROUNDS);
        sound.playEffect(sfx::SAD);
        Serial.printf("[BatEars] %s\n", g_status);
        redraw = true;
        break;
      case FeedbackKind::FREEZE_GAME: {
        char big[24];
        snprintf(big, sizeof big, "Game: %u/%u", (unsigned)f.arg, (unsigned)mcfg::FREEZE_ROUNDS);
        const bool won = f.arg >= mcfg::FREEZE_WIN;
        flash(big, won ? "you win! again?" : "new game!", won ? sfx::LEVELUP : sfx::SAD, 2500);
        g_status[0] = 0;
        Serial.printf("[BatEars] game over: %u correct\n", (unsigned)f.arg);
        break;
      }
      case FeedbackKind::RULE_OK:
        g_rule = (RuleAction)f.arg;
        g_ruleSent = false;
        note(RuleNote::RULE_ACCEPTED);
        Serial.printf("[BatEars] rule: IF thing in front THEN %s\n", actionName(f.arg));
        enterPlayOrRun(now);
        snprintf(small, sizeof small, "IF thing THEN %s", actionName(f.arg));
        flash("Rule sent!", small, sfx::LEVELUP, 1500);
        break;
      case FeedbackKind::RULE_BLOCKED:
        note(RuleNote::BLOCKED);
        Serial.printf("[BatEars] %s blocked: not counted\n", actionName(f.arg));
        break;
      case FeedbackKind::RULE_REFUSED:
        note(RuleNote::RULE_REFUSED);
        g_ruleSent = false;
        if (isStory()) flash("Same idea!", "try a different one", sfx::ERROR, 1500);
        else flash("Not here", "pick another THEN", sfx::ERROR, 1500);
        break;
      case FeedbackKind::RULE_TRIGGERED:
        if (f.arg) g_count = f.arg;
        note(f.arg ? RuleNote::WORKED : RuleNote::JUST_FOR_FUN);
        if (g_index == 2) {
          if (f.arg) snprintf(g_status, sizeof g_status, "It worked! %u", (unsigned)f.arg);
          else snprintf(g_status, sizeof g_status, "Just for fun!");  // only STOP wins stars in 3.3
        }
        else snprintf(g_status, sizeof g_status, "caught %u/%u", (unsigned)f.arg, (unsigned)mcfg::GUARD_WIN);
        Serial.printf("[BatEars] %s\n", g_status);
        redraw = true;
        break;
      case FeedbackKind::SCENE_NEXT:
        g_scene = f.arg < mission::SCENE_COUNT ? f.arg : 0;
        Serial.printf("[BatEars] scene: %s%s\n", kScene[g_scene], g_newIdea ? " (another idea)" : "");
        if (g_state != PREP && g_state != INVITE && g_state != SHOW) openScene();  // else it opens when that screen ends
        break;
      case FeedbackKind::SCENE_SOLVED:
      case FeedbackKind::SCENE_WRONG: {
        const bool ok = f.kind == FeedbackKind::SCENE_SOLVED;
        motion.stop();
        g_inAction = false;
        if (ok) g_count = f.arg;
        note(ok ? RuleNote::SCENE_SOLVED : RuleNote::SCENE_WRONG);
        g_newIdea = g_newIdea && !ok;  // a wrong other idea: the same scene once more
        snprintf(small, sizeof small, "%u scene%s done", (unsigned)f.arg, f.arg == 1 ? "" : "s");
        face.message(ok ? "Solved!" : "Not quite!", ok ? small : "try another THEN");
        sound.playEffect(ok ? sfx::HAPPY : sfx::SAD);
        lights.effect(en::effect::PULSE, ok ? 0x00FF40 : 0xFF8000);
        Serial.printf("[BatEars] %s\n", ok ? "scene solved" : "wrong for this scene");
        g_state = SHOW;
        g_askNext = false;
        g_until = now + BAT_RESULT_MS;
        break;
      }
      case FeedbackKind::SENSE_ASK:
        if (g_state == SHOW) g_askNext = true;
        else ask = true;
        break;
      case FeedbackKind::SENSE_EXTRA:  // the second star comes with the first one
        note(RuleNote::STAR_LATER);
        flash(g_index == 0 ? "Long peekaboo!" : "Good idea!", "star 2 after star 1", sfx::HAPPY, 2000);
        Serial.println("[BatEars] second star goal met, waiting for the first star");
        break;
      case FeedbackKind::SENSE_STARS:
        g_stars = f.arg;
        g_note = RuleNote::STAR_EARNED;
        if (r.phase == Phase::RUNNING) {  // the bonus ends the attempt: "Saving..." follows
          snprintf(small, sizeof small, "%u of 3 stars! %s", (unsigned)f.arg, g_index == 1 ? "Again?" : "Go on");
          flash("Well done!", small, sfx::LEVELUP, 2000);
        }
        Serial.printf("[BatEars] stars so far: %u\n", (unsigned)f.arg);
        break;
      case FeedbackKind::HINT_NUDGE:
        if (g_state == PLAY || g_state == RUN || g_state == PICK) showHint();
        break;
      case FeedbackKind::CELEBRATE: {  // saved: only now the stars are real
        g_saved = true;
        g_stars = f.arg;
        snprintf(small, sizeof small, "%u of 3 stars", (unsigned)f.arg);  // as Adventures 1 and 2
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
      case FeedbackKind::SAVE_PROBLEM: face.message("Oops", "Can't save"); break;
      default: break;
    }
  }
  if (redraw && !g_overlay && (g_state == PLAY || g_state == RUN)) drawBase();
  if (ask && g_state != DONE) openAsk();

  switch (r.phase) {
    case Phase::RUNNING:
      if (g_leaving) {  // left with no stars: nothing to save
        g_runner.cancel(now);
        g_leave = true;
      }
      break;
    case Phase::EVALUATING:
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
      if (g_state != NOTICE && g_state != OFF) g_note = RuleNote::SAVE_FAILED;
      if (g_state != NOTICE && g_state != OFF) notice("Oops", "Can't save", 3000);
      break;
    default:
      break;
  }
}

// PREP: the runner's invitation, then this mission's intro (3.2: Echo Discovery), then play.
struct Screen {
  const char* big;
  const char* small;
};
static const Screen kEcho[] = {
    {"Echo Discovery", "I hear like a bat!"},
    {"Bat Ears", "I send a sound..."},
    {"...and listen", "for the echo back"},
    {"Red Light Green", "hand in front=freeze"},
};
static void openRules() {
  if (isStory()) openScene();
  else openPicker();
}
static void prepTick(uint32_t now) {
  if (g_runner.phase() != Phase::RUNNING || (int32_t)(now - g_until) < 0) return;
  if (g_index == 1 && g_intro < sizeof kEcho / sizeof kEcho[0]) {
    face.message(kEcho[g_intro].big, kEcho[g_intro].small);
    sound.playEffect(g_intro == 1 || g_intro == 2 ? sfx::BEEP : sfx::HAPPY);
    g_intro++;
    g_until = now + 2500;
    return;
  }
  g_status[0] = 0;
  if (!isRules()) {
    enterPlayOrRun(now);
  } else if (g_player != RulePlayer::NONE) {  // the app has joined already
    openRules();
  } else {  // who plays: the app, or the remote when no app answers
    g_state = INVITE;
    g_inviteApp = g_appUp;
    face.message(g_inviteApp ? "Look at the app" : "App not connected", g_inviteApp ? "A: use the remote" : "use the remote");
    sound.playEffect(sfx::BEEP);
    g_until = now + (g_inviteApp ? BAT_APP_WAIT_MS : BAT_NO_APP_MS);
  }
}

static void answer(bool yes, uint32_t now) {  // to openAsk's question
  if (!queue(SenseEvent::Kind::ANSWER, RuleAction::NONE, yes)) return;
  if (yes) g_newIdea = isStory();
  if (isStory()) return;  // 3.4: SCENE_NEXT follows in this tick
  enterPlayOrRun(now);
  if (!yes) flash("Try another thing!", "a book, a toy...", sfx::BEEP, 2000);
}

static bool leaveMission(uint32_t now) {  // the stars earned so far are saved first
  if (g_state == PREP || g_state == INVITE) {  // nothing played yet
    g_runner.cancel(now);
    g_leave = true;
    return true;
  }
  if (!queue(SenseEvent::Kind::LEAVE)) return false;
  motion.stop();
  g_leaving = true;
  return true;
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
  g_leave = g_leaving = g_hasPending = g_ruleSent = false;
  g_status[0] = 0;
  g_scene = 0;
  g_newIdea = g_askNext = false;
  g_overlay = false;
  g_rule = RuleAction::NONE;
  g_pick = RuleAction::STOP;
  g_player = RulePlayer::NONE;
  g_attempt = 0;
  g_told = RuleMissionView();
  g_note = RuleNote::NONE;
  g_count = g_stars = 0;
  g_saved = false;
  resetBehaviour();
  resetInput();
  lights.off();
  if (missionId < (uint8_t)MissionId::M3_1 || missionId > (uint8_t)MissionId::M3_5 || !g_ready) {
    g_state = PREP;
    notice("Not available", "missions need a profile", 2500);
    return;
  }
  g_index = (uint8_t)(missionId - (uint8_t)MissionId::M3_1);
  const MissionRunner::BeginResult b = g_runner.startAttempt(static_cast<MissionId>(missionId), millis());
  Serial.printf("[BatEars] start %s: %d\n", kInfo[g_index].id, (int)b);
  g_state = PREP;
  g_intro = 0;
  switch (b) {
    case MissionRunner::BeginResult::OK:
      g_until = millis() + 2500;
      if (isRules()) g_attempt = g_runner.key().attemptId;
      break;
    case MissionRunner::BeginResult::LOCKED: notice("Locked", "finish earlier missions", 2500); break;
    case MissionRunner::BeginResult::NO_PROFILE: notice("Who's playing?", "select a profile", 2500); break;
    case MissionRunner::BeginResult::BUSY: notice("Wait", "still saving", 2000); break;
    default: notice("Oops", "can't load progress", 2500); break;
  }
}

void end() {
  if (g_state == OFF) return;
  motion.stop();
  if (g_runner.phase() == Phase::PREPARING || g_runner.phase() == Phase::RUNNING) g_runner.cancel(millis());
  lights.off();
  g_state = OFF;
  Serial.println("[BatEars] Bat Ears off");
}

void service() {
  if (g_state == OFF && g_runner.phase() == Phase::EVALUATING) g_runner.step(millis(), mission::Observation());
}

void onCard(int8_t) {}  // cards play no part in Adventure 3

// ---- the app (3.3-3.5). Called between ticks, from the main loop.
static RulePhase phaseNow() {
  if (g_saved) return RulePhase::DONE;
  if (g_leave) return RulePhase::ENDED;
  switch (g_state) {
    case PREP:
    case INVITE: return RulePhase::INVITING;
    case PICK: return RulePhase::PICKING;
    case RUN: return RulePhase::RUNNING;
    case WAIT: return RulePhase::WAITING;
    case SHOW: return RulePhase::RESULT;
    case ASK: return RulePhase::ASKING;
    case DONE: return RulePhase::SAVING;
    default: return RulePhase::ENDED;
  }
}

bool appState(RuleMissionView& v) {
  if (!g_attempt) return false;
  v = RuleMissionView();
  v.attemptId = g_attempt;
  v.missionId = (MissionId)((uint8_t)MissionId::M3_1 + g_index);
  v.seq = g_told.seq;
  v.player = g_player;
  v.phase = phaseNow();
  v.rule = g_rule;
  v.scene = isStory() ? (int8_t)g_scene : (int8_t)-1;
  v.anotherIdea = g_newIdea;
  v.count = g_count;
  v.goal = isStory() ? mcfg::STORY_SCENES : isGuard() ? mcfg::GUARD_WIN : 1;
  v.stars = g_stars;
  v.guarding = isGuard() && v.phase == RulePhase::RUNNING;
  v.guardMs = v.guarding ? millis() - g_guardSince : 0;
  v.wait = v.phase == RulePhase::WAITING ? g_wait : RuleWait::NONE;
  return true;
}

bool takeAppState(RuleMissionView& v) {
  if (g_leaving || !appState(v)) return false;
  const bool over = v.phase == RulePhase::ENDED || g_state == OFF;
  const bool changed = g_note != RuleNote::NONE || !v.sameAs(g_told);
  if (changed) {
    v.seq = (uint16_t)(g_told.seq + 1);
    g_told = v;
    v.note = g_note;
    g_note = RuleNote::NONE;
  }
  if (over) g_attempt = 0;
  return changed;
}

void setAppLink(bool up) {
  if (g_appUp == up) return;
  g_appUp = up;
  if (up || !appPlays()) return;
  g_player = RulePlayer::REMOTE;  // the stars earned so far stay
  Serial.println("[BatEars] app lost: the remote plays");
  if (g_leaving || g_leave) return;
  if (g_state == RUN) toWait("App lost", "tap or A: go on", sfx::ERROR, RuleWait::APP_LOST);
  else if (g_state == PICK && !g_ruleSent) flash("App lost", "use the remote", sfx::ERROR, 1500);
}

static bool open(uint32_t attempt) { return g_attempt && attempt == g_attempt && !g_leaving && !g_leave; }

bool appJoin(uint32_t attempt) {
  if (!open(attempt) || !g_appUp) return false;
  if (g_state != PREP && g_state != INVITE && g_state != PICK && g_state != WAIT) return false;
  if (appPlays()) return true;
  g_player = RulePlayer::APP;
  Serial.println("[BatEars] the app plays");
  if (g_state == PICK && !g_overlay && !g_ruleSent) drawBase();
  return true;
}

bool appRule(uint32_t attempt, uint8_t action) {
  if (!open(attempt) || !appPlays() || g_state != PICK || g_ruleSent) return false;
  if (action < 1 || action > mission::RULE_ACTION_MAX) return false;
  if (!queue(SenseEvent::Kind::RULE_SET, (RuleAction)action)) return false;
  g_pick = (RuleAction)action;
  g_ruleSent = true;
  g_overlay = false;
  face.message("Rule from app", actionName(action));
  Serial.printf("[BatEars] rule from the app: THEN %s\n", actionName(action));
  return true;
}

bool appInput(uint32_t attempt, RuleInput input) {
  if (!open(attempt) || !appPlays()) return false;
  const uint32_t now = millis();
  switch (input) {
    case RuleInput::GO_ON:
      if (g_state != WAIT) return false;
      enterPlayOrRun(now);
      return true;
    case RuleInput::CHANGE_RULE:
      if (g_state != RUN && g_state != WAIT) return false;
      openPicker();
      return true;
    case RuleInput::YES:
    case RuleInput::NO:
      if (g_state != ASK || g_hasPending) return false;
      answer(input == RuleInput::YES, now);
      return true;
    case RuleInput::LEAVE:
      if (g_state == DONE || g_state == NOTICE || g_state == OFF) return false;
      return leaveMission(now);
  }
  return false;
}

void tick(uint32_t dtMs) {
  if (g_state == OFF || g_leave) return;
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
  const int8_t jx = remote.joyX();
  int8_t joyStep = 0;
  if (!g_joyLatch && (jx > 60 || jx < -60)) {
    g_joyLatch = true;
    joyStep = jx > 0 ? 1 : -1;
  } else if (jx > -30 && jx < 30) {
    g_joyLatch = false;
  }

  if (g_overlay && (g_state == PLAY || g_state == RUN || g_state == PICK) && (int32_t)(now - g_until) >= 0) {
    g_overlay = false;
    if (!(g_state == RUN && isGuard())) lights.off();
    if (g_state == RUN && isGuard()) lights.effect(en::effect::PULSE, 0x0040FF);
    if (g_state == PLAY && g_index == 1) lights.setAll(g_red ? 0xFF0000 : 0x00C000);
    drawBase();
  }

  if (!g_leaving) switch (g_state) {  // left from the app: only the engine still has to hear it
    case NOTICE:
      if ((int32_t)(now - g_until) >= 0) g_leave = true;
      return;  // no attempt to step
    case PREP:
      if (bPress) {
        leaveMission(now);
        return;
      }
      prepTick(now);
      break;
    case INVITE:  // the app joins (appJoin); A, no answer or a lost app: the remote plays
      if (bPress) {
        leaveMission(now);
        return;
      }
      if (g_player == RulePlayer::NONE && (aPress || (g_inviteApp && !g_appUp) || (int32_t)(now - g_until) >= 0)) g_player = RulePlayer::REMOTE;
      if (g_player != RulePlayer::NONE) openRules();
      break;
    case PLAY:
    case RUN: {
      // Safety: remote A + B held, or lifted / tilted while the wheels drive (as for Blocks programs)
      g_abMs = (a && b) ? g_abMs + dtMs : 0;
      const bool driving = fabsf(motion.outLeft()) > 5.0f || fabsf(motion.outRight()) > 5.0f;
      const bool tilted = s.imuOk && (fabsf(s.pitch) > LIFT_STOP_DEG || fabsf(s.roll) > LIFT_STOP_DEG || s.accelZ < -0.3f);
      g_liftMs = (driving && tilted) ? g_liftMs + dtMs : 0;
      if (g_liftMs >= LIFT_STOP_MS) {
        toWait("Put me down", "tap or A: go on", sfx::ERROR, RuleWait::LIFTED);
      } else if (g_abMs >= REMOTE_STOP_HOLD_MS) {
        toWait("Stopped", "tap or A: go on", sfx::ERROR, RuleWait::STOPPED);
      } else if (bPress) {
        if (g_state == RUN) openPicker();                                 // change the rule
        else leaveMission(now);
      } else {
        behave(now);
        if (g_state == RUN && isGuard() && !g_overlay && now - g_lastSecond >= 1000) {
          g_lastSecond = now;
          drawBase();  // the guard clock
        }
      }
      break;
    }
    case WAIT:
      if (aPress || touchPress) {
        enterPlayOrRun(now);
      } else if (bPress) {
        if (isRules()) openPicker();
        else leaveMission(now);
      }
      break;
    case PICK:
      if (g_ruleSent) break;  // waiting for the mission's answer
      if (bPress) {
        leaveMission(now);
      } else if (appPlays()) {  // the remote makes no rules now; A held gives it the mission
        g_takeMs = aPress ? 1 : (a && !b && g_takeMs) ? g_takeMs + dtMs : 0;
        if (g_takeMs >= BAT_TAKE_MS) {
          g_takeMs = 0;
          g_player = RulePlayer::REMOTE;
          flash("Remote plays", "pick THEN, then A", sfx::BEEP, 1500);
        }
      } else if (aPress) {
        if (queue(SenseEvent::Kind::RULE_SET, g_pick)) g_ruleSent = true;
      } else if (joyStep || touchPress) {
        g_pick = nextPick(joyStep ? joyStep : 1);
        sound.playEffect(sfx::BEEP);
        g_overlay = false;
        drawBase();
      }
      break;
    case SHOW:  // 3.4: the result, then the question or the next (or the same) scene
      if ((int32_t)(now - g_until) >= 0) {
        lights.off();
        if (g_askNext) openAsk();
        else openScene();
        g_askNext = false;
      }
      break;
    case ASK:  // pat (or A) = yes; B or no pat in BAT_ASK_MS = no
      if (touchPress || aPress) {
        answer(true, now);
      } else if (bPress || (int32_t)(now - g_until) >= 0) {
        answer(false, now);
      }
      break;
    case DONE:
    case OFF:
      break;
  }
  stepRunner(now);
  g_leaving = false;
  if ((g_state == PLAY || g_state == RUN) && g_runner.phase() != Phase::RUNNING) motion.stop();  // cancelled under us
}

}  // namespace batears
