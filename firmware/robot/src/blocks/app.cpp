#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "platform.h"

#include "blocks_config.h"
#include "card_coding.h"
#include "bat_ears.h"
#include "card_magic.h"
#include "road_runner.h"
#include "sensor_hub.h"
#include "protocol.h"
#include "robot_host.h"
#include "face.h"
#include "lights.h"
#include "motion.h"
#include "remote_link.h"
#include "sound.h"
#include "storage.h"
#include "../profiles/MissionStore.h"

namespace app {

static elx::VM g_vm(robotHost);
static uint8_t g_runningSlot = 0xFF;
static bool g_wasRunning = false;

struct Settings {
  uint8_t magic = 0xE5;
  uint8_t autorun = 0xFF;
  uint8_t reserved[6] = {0};
};
static Settings g_settings;

static bool g_idleDirty = true;
static uint32_t g_menuAt = 0;  // when to show the idle screen again after a program
static uint32_t g_abHeldMs = 0;
static uint32_t g_bHeldMs = 0;  // remote B held alone while a program runs
static uint32_t g_magCalEnd = 0;

// ---- "My Programs" list on the robot (touch: tap = next, hold = run; remote: joystick + A, B = leave)
static uint8_t g_slots[elx::LIMIT_NUM_SLOTS];
static char g_labels[elx::LIMIT_NUM_SLOTS][20];
static const char* g_labelPtrs[elx::LIMIT_NUM_SLOTS];
static uint8_t g_count = 0, g_sel = 0;
static bool g_prevTouch = false;
static bool g_ignorePress = true;  // a press that began outside the list (opening it, e-stop, a program) is ignored
static bool g_longFired = false;
static bool g_launchHold = false;  // the press that started a program: not an e-stop until released
static int8_t g_lastJoy = 0;
static bool g_lastA = true, g_lastB = true;
static uint32_t g_lastInputMs = 0;
static bool g_leaveRequest = false;
static uint32_t g_liftMs = 0;
static bool g_safetyStop = false;  // the last program was ended by an e-stop or the lift stop    // lift / tilt while driving, for the safety stop

static profiles::MissionStore* g_profileStore = nullptr;
static bool g_protectedSlots = false;
static bool g_refreshProfileList = false;
static bool g_profileListError = false;
enum class LocalProgramJob { None, List, Load, Discard };
static LocalProgramJob g_programJob = LocalProgramJob::None;
static uint8_t g_programSlot = 0xFF;
static uint8_t g_programImage[elx::LIMIT_MAX_PROGRAM_BYTES];
static bool startImage(const uint8_t* image, size_t length, bool launchHold, uint8_t slot,
                       elx::LoadError* err);

void configureProfilePrograms(bool protectedSlots, profiles::MissionStore* store) {
  g_protectedSlots = protectedSlots;
  g_profileStore = store;
  slotsChanged();
}

bool profileProgramsProtected() { return g_protectedSlots; }

static bool g_appGranted = false;  // the app link may use programs
static uint16_t g_scope = 1;       // changes with the active child (spec: never 0)
static uint8_t g_scopeState = 0;
static uint32_t g_scopeProfile = 0, g_scopeGeneration = 0;
static bool g_appRun = false;      // the running program was started from the app link
enum class LinkJob : uint8_t { None, List, Run, Save, Erase };
static LinkJob g_linkJob = LinkJob::None;
static uint8_t g_linkSlot = 0;
static uint16_t g_linkScope = 0;

static void stopAppRun() {
  if (g_appRun && g_vm.running()) {
    stopProgram();
    vmlink::notifyStatus();
  }
  g_appRun = false;
}

void setAppSession(bool linked, uint8_t state, uint32_t profileId, uint32_t generation) {
  const uint32_t pid = state == 1 ? profileId : 0;
  const uint32_t gen = state == 1 ? generation : 0;
  if (state != g_scopeState || pid != g_scopeProfile || gen != g_scopeGeneration) {
    g_scopeState = state;
    g_scopeProfile = pid;
    g_scopeGeneration = gen;
    if (++g_scope == 0) g_scope = 1;
    stopAppRun();
  }
  if (!linked) stopAppRun();
  g_appGranted = linked;
}

bool appSessionGranted() { return g_appGranted; }
uint16_t appScope() { return g_scope; }
uint8_t appScopeState() { return g_scopeState; }

static void addSlot(uint8_t slot, const char* name) {
  g_slots[g_count] = slot;
  snprintf(g_labels[g_count], sizeof g_labels[0], "%u %.16s", (unsigned)(slot + 1), name[0] ? name : "(no name)");
  g_labelPtrs[g_count] = g_labels[g_count];
  g_count++;
}

static void finishSlots() {
  if (g_sel >= g_count) g_sel = g_count ? g_count - 1 : 0;
  g_idleDirty = true;
}

static bool licenceEarned() {
  if (!g_profileStore) return false;
  const auto owner = g_profileStore->active();
  mission::ProgressView progress;
  const auto licenceMission = static_cast<uint8_t>(mission::MissionId::M4_7);
  return owner.valid && g_profileStore->read(owner.profileId, owner.generation, progress) &&
         progress.bestStars[licenceMission - 1] != 0;
}

void pollProfilePrograms(bool allowList) {
  if (!g_profileStore) return;
  if (!allowList && g_programJob != LocalProgramJob::None) {
    if (g_programJob == LocalProgramJob::List) g_refreshProfileList = true;
    g_programJob = LocalProgramJob::Discard;
  }
  if (g_programJob != LocalProgramJob::None) {
    profiles::MissionStore::ProgramReply reply{};
    if (!g_profileStore->takeProgramReply(reply)) return;
    const auto finished = g_programJob;
    g_programJob = LocalProgramJob::None;
    if (finished == LocalProgramJob::List) {
      g_count = 0;
      g_profileListError = reply.status != profile_storage::ProgramResult::Ok;
      if (reply.slots) {
        for (uint8_t slot = 0; slot < elx::LIMIT_NUM_SLOTS; ++slot)
          if (reply.slots[slot].size) addSlot(slot, reply.slots[slot].name);
      }
      finishSlots();
    } else if (finished == LocalProgramJob::Load) {
      if (reply.bytes && reply.length && licenceEarned()) {
        memcpy(g_programImage, reply.bytes, reply.length);
        if (startImage(g_programImage, reply.length, sensors.state().touch[0], g_programSlot, nullptr))
          return;
      }
      face.message("Can't run", "Check saved program");
      g_menuAt = millis() + 2000;
    }
  }
  if (allowList && g_refreshProfileList) {
    const auto owner = g_profileStore->active();
    if (owner.valid && g_profileStore->requestProgram(owner, profiles::MissionStore::ProgramOperation::List)) {
      g_refreshProfileList = false;
      g_programJob = LocalProgramJob::List;
      g_idleDirty = true;
    }
  }
}

elx::VM& vm() { return g_vm; }
bool running() { return g_vm.running(); }
bool stoppedBySafety() { return g_safetyStop; }
uint8_t runningSlot() { return g_vm.running() ? g_runningSlot : 0xFF; }
uint8_t autorunSlot() { return g_settings.autorun; }

bool setAutorun(uint8_t slot) {
  g_settings.autorun = slot;  // stored for the app; the Home firmware never autoruns
  return storage::saveBlob("/settings.bin", &g_settings, sizeof g_settings);
}

void slotsChanged() {
  g_count = 0;
  if (g_protectedSlots) {
    g_refreshProfileList = true;
    g_profileListError = false;
    finishSlots();
    return;
  }
  for (uint8_t slot = 0; slot < elx::LIMIT_NUM_SLOTS; ++slot) {
    SlotInfo in = storage::slotInfo(slot);
    if (in.used) addSlot(slot, in.name);
  }
  finishSlots();
}

uint32_t lastInputMs() { return g_lastInputMs; }
bool takeLeaveRequest() {
  bool r = g_leaveRequest;
  g_leaveRequest = false;
  return r;
}

bool runSlot(uint8_t slot, elx::LoadError* err) {
  if (g_protectedSlots) return false;
  if (g_magCalEnd) return false;  // busy calibrating
  if (err) *err = elx::LoadError::OK;
  size_t n = storage::loadSlot(slot, g_programImage, sizeof g_programImage);
  if (n == 0) return false;
  return startImage(g_programImage, n, g_launchHold, slot, err);
}

bool runScratch(const uint8_t* image, size_t length, elx::LoadError* err) {
  if (!startImage(image, length, false, 0xFE, err)) return false;
  g_appRun = true;
  return true;
}

bool linkProgramActive() { return g_linkJob != LinkJob::None; }

bool linkProgramBegin(LinkOp op, uint8_t slot, const uint8_t* bytes, size_t length) {
  if (!g_profileStore || !g_protectedSlots || !g_appGranted || g_linkJob != LinkJob::None ||
      g_programJob != LocalProgramJob::None) return false;
  const auto owner = g_profileStore->active();
  if (!owner.valid) return false;
  using Operation = profiles::MissionStore::ProgramOperation;
  const Operation operation = op == LinkOp::List ? Operation::List : op == LinkOp::Run ? Operation::Load
                            : op == LinkOp::Save ? Operation::Save : Operation::Erase;
  if (!g_profileStore->requestProgram(owner, operation, slot, bytes, length)) return false;
  g_linkJob = op == LinkOp::List ? LinkJob::List : op == LinkOp::Run ? LinkJob::Run
            : op == LinkOp::Save ? LinkJob::Save : LinkJob::Erase;
  g_linkSlot = slot;
  g_linkScope = g_scope;
  return true;
}

bool linkProgramPoll(LinkReply& out) {
  if (g_linkJob == LinkJob::None || !g_profileStore) return false;
  profiles::MissionStore::ProgramReply reply{};
  if (!g_profileStore->takeProgramReply(reply)) return false;
  const LinkJob job = g_linkJob;
  g_linkJob = LinkJob::None;
  out = LinkReply{};
  using Result = profile_storage::ProgramResult;
  out.outcome = reply.status == Result::Ok ? LinkOutcome::Ok : reply.status == Result::Empty ? LinkOutcome::Empty
              : reply.status == Result::Rejected ? LinkOutcome::Rejected : LinkOutcome::Storage;
  if (out.outcome != LinkOutcome::Ok) return true;
  if (job == LinkJob::List && reply.slots) {
    for (uint8_t i = 0; i < elx::LIMIT_NUM_SLOTS; ++i) {
      out.slots[i].size = (uint16_t)reply.slots[i].size;
      memcpy(out.slots[i].name, reply.slots[i].name, sizeof out.slots[i].name);
    }
  } else if (job == LinkJob::Run) {
    // The reply is only good while the same child is active and the link still holds its grant.
    if (!reply.bytes || !reply.length || reply.length > sizeof g_programImage || g_scope != g_linkScope || !g_appGranted) {
      out.outcome = LinkOutcome::Rejected;
    } else {
      memcpy(g_programImage, reply.bytes, reply.length);
      elx::LoadError le = elx::LoadError::OK;
      if (startImage(g_programImage, reply.length, false, g_linkSlot, &le)) g_appRun = true;
      else {
        out.outcome = le == elx::LoadError::OK ? LinkOutcome::Rejected : LinkOutcome::LoadError;
        out.loadError = le;
      }
    }
  } else if (job == LinkJob::Save || job == LinkJob::Erase) {
    slotsChanged();
  }
  return true;
}

bool runImage(const uint8_t* img, size_t len, bool launchHold, elx::LoadError* err) {
  return startImage(img, len, launchHold, 0xFF, err);
}

static bool startImage(const uint8_t* img, size_t len, bool launchHold, uint8_t slot, elx::LoadError* err) {
  if (g_magCalEnd || roadrun::active()) return false;
  g_appRun = false;
  elx::LoadError le = g_vm.load(img, len, RobotHost::syscallSupported, RobotHost::eventSupported);
  if (err) *err = le;
  if (le != elx::LoadError::OK) return false;
  g_runningSlot = slot;
  g_launchHold = launchHold;
  g_safetyStop = false;
  lights.off();
  g_vm.start();
  vmlink::notifyStatus();
  return true;
}

void stopProgram() {
  if (g_programJob == LocalProgramJob::Load) g_programJob = LocalProgramJob::Discard;
  g_vm.stop();
  motion.stop();
}

void startIrCalibration() {
  if (g_vm.running()) stopProgram();
  sensors.beginIrCalibration();
  face.message("Calibrating", "slide over line + floor");
}

bool startMagCalibration() {
  if (!sensors.state().magOk) return false;
  if (g_vm.running()) stopProgram();
  sensors.beginMagCalibration();
  motion.setMotors(-MAG_CAL_SPIN_SPEED, MAG_CAL_SPIN_SPEED);  // spin in place
  face.message("Compass", "spinning...");
  g_magCalEnd = millis() + MAG_CAL_MS;
  return true;
}

bool magCalibrating() { return g_magCalEnd != 0; }

bool finishIrCalibration() {
  sensors.endIrCalibration();
  g_idleDirty = true;
  return storage::saveBlob("/ircal.bin", &sensors.calibration(), sizeof(IrCalibration));
}

void begin() {
  Settings s;
  if (storage::loadBlob("/settings.bin", &s, sizeof s) && s.magic == 0xE5) g_settings = s;
  IrCalibration cal;
  if (storage::loadBlob("/ircal.bin", &cal, sizeof cal)) sensors.calibration() = cal;
  MagCalibration mc;
  if (storage::loadBlob("/magcal.bin", &mc, sizeof mc) && mc.valid) sensors.magCalibration() = mc;
  robotHost.errorReporter = vmlink::reportError;
  slotsChanged();
}

void showIdle() {
  if (g_protectedSlots) slotsChanged();
  g_idleDirty = true;
  g_ignorePress = true;  // a press still down from opening the list is not a list action
  g_prevTouch = true;
  g_lastA = g_lastB = true;
  g_lastInputMs = millis();
}

static void drawList() {
  if (g_count == 0) {
    if (g_protectedSlots) {
      const char* message = "Select a profile";
      if (g_programJob == LocalProgramJob::List) message = "Loading...";
      else if (g_profileListError) message = "Can't read programs";
      else if (g_profileStore && g_profileStore->active().valid) message = "No saved programs";
      face.message("My Programs", message);
      return;
    }
    face.message("My Programs", vmlink::bleConnected() ? "Ready for a program" : "none yet: make one in the app");
    return;
  }
  face.menu("My Programs", g_labelPtrs, g_count, g_sel, "tap: next  hold: run");
}

void tick(uint32_t dtMs) {
  const uint32_t now = millis();
  const SensorState& s = sensors.state();

  // ---- Compass self-calibration: the robot spins in place, then saves.
  if (g_magCalEnd) {
    bool abort = (remote.button(REMOTE_BTN_A) && remote.button(REMOTE_BTN_B)) || s.touch[0];
    if (abort) {
      g_magCalEnd = 0;
      motion.stop();
      sensors.cancelMagCalibration();
      Serial.println("MAGCAL CANCELLED");
      face.message("Cancelled", "");
      g_menuAt = now + 1000;
      return;
    }
    if ((int32_t)(now - g_magCalEnd) >= 0) {
      g_magCalEnd = 0;
      motion.stop();
      bool ok = sensors.endMagCalibration() &&
                storage::saveBlob("/magcal.bin", &sensors.magCalibration(), sizeof(MagCalibration));
      const MagCalibration& mc = sensors.magCalibration();
      if (ok)
        Serial.printf("MAGCAL OK x %d..%d y %d..%d z %d..%d field %.0f\n", mc.min[0], mc.max[0], mc.min[1],
                      mc.max[1], mc.min[2], mc.max[2], mc.baseline);
      else
        Serial.println("MAGCAL FAILED (spin on a flat floor, away from metal and magnets)");
      face.message(ok ? "Compass ready" : "Try again", ok ? "" : "spin on a flat floor");
      sound.playEffect(ok ? sfx::LEVELUP : sfx::ERROR);
      g_menuAt = now + 1500;
    }
    return;
  }

  // ---- Emergency stop: hold remote A + B together, or hold the touch sensor (always active).
  bool ab = remote.button(REMOTE_BTN_A) && remote.button(REMOTE_BTN_B);
  g_abHeldMs = ab ? g_abHeldMs + dtMs : 0;
  uint32_t held = s.touchHeldMs[0];
  const bool bAlone = remote.button(REMOTE_BTN_B) && !remote.button(REMOTE_BTN_A);
  g_bHeldMs = (g_vm.running() && bAlone) ? g_bHeldMs + dtMs : 0;
  if (!s.touch[0]) g_launchHold = false;
  if (g_vm.running() && (g_abHeldMs >= REMOTE_STOP_HOLD_MS || g_bHeldMs >= REMOTE_B_STOP_MS ||
                         (held >= TOUCH_STOP_MS && !g_launchHold && !cardcode::active()))) {
    Serial.printf("[Blocks] program stopped (%s)\n", g_bHeldMs >= REMOTE_B_STOP_MS ? "remote B held" : "e-stop");
    g_bHeldMs = 0;
    stopProgram();
    g_safetyStop = true;
    face.message("Stopped", "");
    sound.playEffect(sfx::BEEP);
    g_lastA = g_lastB = true;  // the held button must be released before it counts in the list
  }

  // ---- Lift / tilt safety stop: tilted or upside down WHILE the wheels drive.
  const bool driving = fabsf(motion.outLeft()) > 5.0f || fabsf(motion.outRight()) > 5.0f;
  const bool tilted = s.imuOk && (fabsf(s.pitch) > LIFT_STOP_DEG || fabsf(s.roll) > LIFT_STOP_DEG || s.accelZ < -0.3f);
  g_liftMs = (g_vm.running() && driving && tilted) ? g_liftMs + dtMs : 0;
  if (g_liftMs >= LIFT_STOP_MS) {
    g_liftMs = 0;
    stopProgram();
    g_safetyStop = true;
    face.message("Put me down", "program stopped");
    sound.playEffect(sfx::ERROR);
    Serial.println("[Blocks] lift/tilt stop: program stopped");
    g_menuAt = now + 2500;
  }

  // ---- Program start/stop transitions -> status to app, return to launcher later.
  bool run = g_vm.running();
  if (run != g_wasRunning) {
    g_wasRunning = run;
    vmlink::notifyStatus();
    if (!run) g_menuAt = now + 1500;
  }
  // ---- Card Coding owns the touch pad and the screen (cards: src/blocks/card_coding)
  if (cardcode::active()) {
    cardcode::tick(dtMs);
    g_prevTouch = s.touch[0];
    g_ignorePress = true;  // a press from Card Coding never reaches the list afterwards
    return;
  }
  // ---- Card Magic (Adventure 2 missions: src/blocks/card_magic) likewise
  if (cardmagic::active()) {
    cardmagic::tick(dtMs);
    g_prevTouch = s.touch[0];
    g_ignorePress = true;
    return;
  }
  // ---- Bat Ears (Adventure 3 missions: src/blocks/bat_ears) likewise
  if (batears::active()) {
    batears::tick(dtMs);
    g_prevTouch = s.touch[0];
    g_ignorePress = true;
    return;
  }
  // ---- Road Runner (Adventure 4 missions: src/blocks/road_runner) likewise
  if (roadrun::active()) {
    roadrun::tick(dtMs);
    g_prevTouch = s.touch[0];
    g_ignorePress = true;
    return;
  }
  if (run) {  // while a program runs, the robot belongs to the program
    g_prevTouch = s.touch[0];
    if (g_prevTouch) g_ignorePress = true;  // touches used by the program don't reach the list
    return;
  }

  // ---- "My Programs" list (no program running)
  if (g_menuAt && (int32_t)(now - g_menuAt) >= 0) {
    g_menuAt = 0;
    g_idleDirty = true;
  }
  bool launch = false;
  const bool touch = s.touch[0];
  const bool listLive = !g_menuAt && !sensors.calibrating();
  if (!listLive && touch) g_ignorePress = true;
  if (listLive) {
    // touch: tap = next program, hold TOUCH_LONGPRESS_MS = run it
    if (touch && !g_ignorePress && !g_longFired && held >= TOUCH_LONGPRESS_MS) {
      g_longFired = true;
      launch = true;
    }
    if (!touch && g_prevTouch && !g_ignorePress && !g_longFired && g_count) {
      g_sel = (uint8_t)((g_sel + 1) % g_count);
      g_idleDirty = true;
      sound.playEffect(sfx::BEEP);
    }
    if (touch || g_prevTouch) g_lastInputMs = now;

    // remote: joystick up/down = choose, A or stick = run, B = leave
    const int8_t jy = remote.joyY();
    const int8_t dir = jy > 60 ? 1 : (jy < -60 ? -1 : 0);
    if (dir != g_lastJoy && dir != 0 && g_count) {
      g_sel = (uint8_t)((g_sel + g_count + (dir > 0 ? -1 : 1)) % g_count);
      g_idleDirty = true;
      g_lastInputMs = now;
    }
    g_lastJoy = dir;
    const bool a = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
    const bool b = remote.button(REMOTE_BTN_B);
    if (a && !g_lastA && !b) launch = true;
    if (b && !g_lastB && !a) {
      Serial.println("[Blocks] remote B: back to the games");
      g_leaveRequest = true;
      g_lastInputMs = now;
    }
    g_lastA = a;
    g_lastB = b;
  }
  if (!touch) {  // released: the next press is a fresh one
    g_ignorePress = false;
    g_longFired = false;
  }
  g_prevTouch = touch;
  if (g_protectedSlots) {
    pollProfilePrograms(!g_leaveRequest && !remote.button(REMOTE_BTN_B) && !tilted && !ab);
    if (g_vm.running()) return;
  }
  if (launch && g_count) {
    g_lastInputMs = now;
    g_launchHold = touch;
    sound.playEffect(sfx::BEEP);
    if (g_protectedSlots) {
      if (!licenceEarned()) {
        face.message("My Programs", "Earn your Licence");
        g_menuAt = now + 2000;
      } else if (g_programJob == LocalProgramJob::None &&
                 g_profileStore->requestProgram(g_profileStore->active(),
                   profiles::MissionStore::ProgramOperation::Load, g_slots[g_sel])) {
        g_programSlot = g_slots[g_sel];
        g_programJob = LocalProgramJob::Load;
      }
      return;
    }
    if (!runSlot(g_slots[g_sel])) {
      face.message("Can't run", "update it in the app");
      sound.playEffect(sfx::ERROR);
      g_menuAt = now + 2000;
    }
    return;
  }
  if (g_idleDirty && !g_menuAt && !sensors.calibrating()) {
    g_idleDirty = false;
    drawList();
  }
}

}  // namespace app
