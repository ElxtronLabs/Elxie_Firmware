#include "blocks.h"
#include <math.h>
#include <string.h>

#include "../communication/EspNowManager.h"
#include "../core/RobotController.h"
#include "../hardware/DisplayController.h"
#include "../hardware/LedController.h"
#undef BLACK  // Adafruit colour macros clash with the block enums
#undef WHITE
#undef INVERSE
#include "app.h"
#include "ble_transport.h"
#include "blocks_config.h"
#include "card_coding.h"
#include "bat_ears.h"
#include "card_magic.h"
#include "road_runner.h"
#include "card_reader.h"
#include "face.h"
#include "grid.h"
#include "lights.h"
#include "motion.h"
#include "motors.h"
#include "platform.h"
#include "protocol.h"
#include "remote_link.h"
#include "robot_host.h"
#include "sensor_hub.h"
#include "sound.h"
#include "storage.h"

namespace blocks {

static RobotController* g_robot = nullptr;
static bool g_active = false;
static uint32_t g_lastTick = 0;
static uint32_t g_idleSince = 0;  // app gone and no program running since...
static bool g_local = false;      // opened from the robot's menu, not by the app

// ---- Factory checks over USB serial (tilt test, live sensor print)
enum TiltStep : uint8_t { TILT_OFF, TILT_LEVEL, TILT_NOSE, TILT_RIGHT };
static TiltStep g_tiltStep = TILT_OFF;
static uint32_t g_tiltStepAt = 0;
static float g_tiltSum[2];  // sums of raw accel X, Y over the end of the current step
static uint16_t g_tiltN = 0;
static float g_tiltAvg[3][2];  // [level, nose, right][x, y]
static bool g_live = false;
static uint32_t g_livePrintAt = 0;
static const uint32_t kTiltStepMs = 6000;    // time per pose
static const uint32_t kTiltSampleMs = 2000;  // averaged over the last 2 s of each pose

static void enter() {
  if (g_active || g_robot->profileSwitching()) return;
  Serial.println("[Blocks] Blocks mode on");
  g_robot->enterBlocks();  // ends a running game / RC drive, stops the motors
  g_active = true;
  g_lastTick = millis();
  g_idleSince = 0;
  sensors.update(0);  // fresh readings before the first program tick
  face.setActive(true);
  lights.off();
  app::showIdle();
}

static void leave() {
  if (!g_active) return;
  Serial.println("[Blocks] Blocks mode off");
  g_active = false;
  g_local = false;
  cardcode::end();
  cardmagic::end();
  batears::end();
  roadrun::end();
  g_tiltStep = TILT_OFF;
  g_live = false;
  app::stopProgram();  // also stops motion, sound and light effects
  motors::release();
  sound.stop();
  lights.off();
  lights.update();  // push the dark frame before the games take the LEDs back
  face.setActive(false);
  g_robot->exitBlocks();  // back to IDLE unless the games already switched mode
}

// Any frame on the Blocks service means the app's Blocks page is open.
static void onCommand(uint8_t) {
  if (EspNowManager::getInstance().isPairing()) return;  // the pairing screen keeps the robot
  enter();
  if (!g_active) return;
  g_local = false;  // the app's Blocks page is talking: it is the app's session now
  if (cardcode::active()) {
    app::stopProgram();
    cardcode::end();
    app::showIdle();
  }
}

// The app's editor closed. Leave Blocks mode (stops its program), unless the robot's own menu or an
// adventure (Card Coding / Card Magic / Bat Ears) owns it.
static void onClose() {
  if (!g_active || g_local || cardcode::active() || cardmagic::active() || batears::active() || roadrun::active()) return;
  leave();
}

static bool (*profileCardHandler)(int8_t) = nullptr;

void setProfileCardHandler(bool (*handler)(int8_t)) {
  profileCardHandler = handler;
}

// One debounced event, routed once.
static void onCard(int8_t ev) {
  Serial.printf("[Cards] event %d, Blocks mode %s\n", (int)ev, g_active ? "on" : "off");
  if (EspNowManager::getInstance().isPairing()) return;
  if (profileCardHandler && profileCardHandler(ev)) return;
  if (cardcode::active()) {
    cardcode::onCard(ev);
    return;
  }
  if (cardmagic::active()) {
    cardmagic::onCard(ev);
    return;
  }
  if (batears::active()) {
    batears::onCard(ev);
    return;
  }
  if (roadrun::active()) {
    roadrun::onCard(ev);
    return;
  }
  // Cards only do something inside Card Coding and Card Magic (opened from the robot's menu).
}

// ------------------------------------------------------------------ factory checks
static const char* const kTiltPrompt[] = {"", "keep it LEVEL", "tip NOSE DOWN", "tip RIGHT side down"};

static void tiltStart(TiltStep step) {
  g_tiltStep = step;
  g_tiltStepAt = millis();
  g_tiltSum[0] = g_tiltSum[1] = 0;
  g_tiltN = 0;
  face.message("Tilt test", kTiltPrompt[step]);
  Serial.printf("TILT STEP %d: %s (about 45 degrees) and hold for %lu s\n", (int)step, kTiltPrompt[step],
                (unsigned long)(kTiltStepMs / 1000));
}

// Raw axis that moved most between two poses: 0 = X, 1 = Y. *sign = direction, *g = size.
static int tiltAxis(const float from[2], const float to[2], int* sign, float* g) {
  float dx = to[0] - from[0], dy = to[1] - from[1];
  int axis = fabsf(dx) >= fabsf(dy) ? 0 : 1;
  float d = axis ? dy : dx;
  *sign = d >= 0 ? 1 : -1;
  *g = fabsf(d);
  return axis;
}

static void tiltFinish() {
  g_tiltStep = TILT_OFF;
  int sN, sR;
  float gN, gR;
  int axN = tiltAxis(g_tiltAvg[0], g_tiltAvg[1], &sN, &gN);
  int axR = tiltAxis(g_tiltAvg[0], g_tiltAvg[2], &sR, &gR);
  Serial.printf("TILT RAW level x=%.2f y=%.2f  nose x=%.2f y=%.2f  right x=%.2f y=%.2f (g)\n", g_tiltAvg[0][0],
                g_tiltAvg[0][1], g_tiltAvg[1][0], g_tiltAvg[1][1], g_tiltAvg[2][0], g_tiltAvg[2][1]);
  if (gN < 0.25f || gR < 0.25f || axN == axR) {
    Serial.println("TILT RESULT UNCLEAR: tip further (about 45 degrees) and hold still, then run tilttest again");
    face.message("Tilt test", "unclear, try again");
    return;
  }
  // pitch = atan2(-a, ..) on the nose axis -> positive (nose down) when that axis goes negative;
  // roll  = atan2(a, z)  on the side axis -> positive (right down) when that axis goes positive.
  const int swap = axN == 1 ? 1 : 0;
  const int pitchSign = sN < 0 ? 1 : -1;
  const int rollSign = sR > 0 ? 1 : -1;
  const bool same = swap == IMU_SWAP_PITCH_ROLL && pitchSign == IMU_PITCH_SIGN && rollSign == IMU_ROLL_SIGN;
  Serial.printf("TILT RESULT IMU_SWAP_PITCH_ROLL %d  IMU_PITCH_SIGN (%+d)  IMU_ROLL_SIGN (%+d)  -> %s\n", swap,
                pitchSign, rollSign, same ? "MATCHES blocks_config.h" : "CHANGE blocks_config.h");
  face.message("Tilt test", same ? "settings OK" : "change settings");
}

static void serialChecksTick(uint32_t now) {
  const SensorState& s = sensors.state();
  if (g_tiltStep != TILT_OFF) {
    uint32_t t = now - g_tiltStepAt;
    if (t >= kTiltStepMs - kTiltSampleMs) {
      g_tiltSum[0] += s.accelX;
      g_tiltSum[1] += s.accelY;
      g_tiltN++;
    }
    if (t >= kTiltStepMs) {
      const int i = (int)g_tiltStep - 1;
      g_tiltAvg[i][0] = g_tiltN ? g_tiltSum[0] / g_tiltN : s.accelX;
      g_tiltAvg[i][1] = g_tiltN ? g_tiltSum[1] / g_tiltN : s.accelY;
      if (g_tiltStep == TILT_RIGHT) tiltFinish();
      else tiltStart((TiltStep)(g_tiltStep + 1));
    }
  }
  if (g_live && (int32_t)(now - g_livePrintAt) >= 0) {
    g_livePrintAt = now + 250;
    Serial.printf("TILT pitch %.0f roll %.0f | accel x %.2f y %.2f z %.2f | heading %.0f mag %d %d %d%s\n", s.pitch,
                  s.roll, s.accelX, s.accelY, s.accelZ, s.heading, s.magRaw[0], s.magRaw[1], s.magRaw[2],
                  sensors.magCalibration().valid ? "" : " (compass not calibrated)");
  }
}

bool serialCommand(const char* line) {
  if (g_robot && g_robot->profileSwitching()) return false;
  if (cards::serialCommand(line)) return true;  // cardtest, calcards
  if (const uint8_t g = gridcmd::kind(line)) {  // grid mat calibration / test (grid.h)
    if (g == 1) {
      if (EspNowManager::getInstance().isPairing()) {
        Serial.println("BUSY pairing");
        return true;
      }
      enter();  // grid steps run in Blocks mode (block engine owns sensors and motors)
    }
    gridcmd::run(line);
    return true;
  }
  const bool known = !strcmp(line, "calmag") || !strcmp(line, "compass?") || !strcmp(line, "tilttest") ||
                     !strcmp(line, "tilt");
  if (!known) return false;
  if (EspNowManager::getInstance().isPairing()) {
    Serial.println("BUSY pairing");
    return true;
  }
  if (!strcmp(line, "compass?")) {
    const MagCalibration& mc = sensors.magCalibration();
    Serial.printf("COMPASS %s %s x %d..%d y %d..%d z %d..%d\n", sensors.state().magOk ? "found" : "missing",
                  mc.valid ? "calibrated" : "not-calibrated", mc.min[0], mc.max[0], mc.min[1], mc.max[1], mc.min[2],
                  mc.max[2]);
    return true;
  }
  enter();  // the checks run in Blocks mode (block engine owns sensors and motors)
  if (!strcmp(line, "calmag")) {
    if (app::startMagCalibration()) Serial.printf("MAGCAL START spinning for %d s\n", MAG_CAL_MS / 1000);
    else Serial.println("MAGCAL FAILED (no magnetometer found)");
  } else if (!strcmp(line, "tilttest")) {
    if (!sensors.state().imuOk) Serial.println("TILT RESULT FAILED (no MPU6050 found)");
    else {
      app::stopProgram();
      g_live = false;
      tiltStart(TILT_LEVEL);
    }
  } else {  // "tilt": live print on/off
    g_live = !g_live;
    g_livePrintAt = 0;
    Serial.println(g_live ? "TILT LIVE ON (send tilt again to stop)" : "TILT LIVE OFF");
  }
  return true;
}


void begin(LedController& leds, DisplayController& display, RobotController& robot) {
  g_robot = &robot;
  hal::initI2c();
  storage::begin();
  motors::begin();
  sound.begin();
  lights.begin(&leds.getStrip());
  face.begin(display.isPresent() ? &display.getDisplay() : nullptr);
  sensors.begin();
  sensors.calibrateGyro(1000);  // robot must be still for ~1 s at boot
  remote.begin();
  vmlink::begin(onCommand, onClose);
  app::begin();
  cards::begin();
  gridcmd::begin();
  Serial.printf("[Blocks] ready: bytecode v%d, %d slots\n", elx::BYTECODE_VERSION, elx::LIMIT_NUM_SLOTS);
}

void attachBle(BLEServer* server) { ble::attach(server); }
void configureAdvertising(BLEAdvertising* adv, const char* name) { ble::configureScanResponse(adv, name); }
void onBleMtu(uint16_t mtu) { ble::onMtu(mtu); }
void onBleDisconnect() { ble::onDisconnect(); }
bool active() { return g_active; }
void openPrograms() {
  if (EspNowManager::getInstance().isPairing()) return;
  enter();
  if (!g_active) return;
  g_local = true;  // back to the menu after LAUNCHER_TIMEOUT_MS without input, or remote B
}
void openCardMagic(uint8_t missionId) {
  if (EspNowManager::getInstance().isPairing()) return;
  enter();
  g_local = true;
  remote.update();  // fresh buttons: the menu's select press must not also run a program
  cardmagic::start(missionId);
}
void openBatEars(uint8_t missionId) {
  if (EspNowManager::getInstance().isPairing()) return;
  enter();
  g_local = true;
  remote.update();  // fresh buttons: the menu's select press must not also send a rule
  batears::start(missionId);
}
void setMissionAppLink(bool up) { batears::setAppLink(up); }
bool missionState(mission::RuleMissionView& out) { return batears::appState(out); }
bool takeMissionState(mission::RuleMissionView& out) { return batears::takeAppState(out); }
bool missionJoin(uint32_t attempt) { return g_active && batears::appJoin(attempt); }
bool missionRule(uint32_t attempt, uint8_t action) { return g_active && batears::appRule(attempt, action); }
bool missionInput(uint32_t attempt, mission::RuleInput input) { return g_active && batears::appInput(attempt, input); }
void openRoadRunner(uint8_t missionId) {
  if (EspNowManager::getInstance().isPairing()) return;
  enter();
  g_local = true;
  remote.update();  // fresh buttons: the menu's select press must not also start a run
  roadrun::start(missionId);
}
void setMissionPorts(mission::ProfilePort* profile, mission::ProgressPort* progress) {
  cardmagic::begin(profile, progress);
  batears::begin(profile, progress);
  roadrun::begin(profile, progress);
}
bool missionSavePending() { return cardmagic::savePending() || batears::savePending() || roadrun::savePending(); }
void openCardCoding() {
  if (EspNowManager::getInstance().isPairing()) return;
  enter();
  if (!g_active) return;
  g_local = true;
  remote.update();  // fresh buttons: the menu's select press must not also start a run
  cardcode::start();
}
void deactivate() { leave(); }

bool cardScanReady() { return cards::initialScanReady(); }

void pollCards() {
  cards::poll(millis());
  const int8_t card = cards::takeEvent();
  if (card != cards::NONE) onCard(card);
}

void loop() {
  vmlink::poll();  // may call enter()
  cardmagic::service();  // a Card Magic result left while saving still gets saved
  batears::service();    // likewise for Adventure 3
  roadrun::service();    // likewise for Adventure 4
  if (!g_active) {
    app::pollProfilePrograms(false);
    return;
  }

  // The game code switched to RC or a game (app command): hand the robot back.
  if (g_robot->getState().mode != TopLevelState::BLOCKS) {
    leave();
    return;
  }

  const uint32_t now = millis();
  uint32_t dt = now - g_lastTick;
  if (dt < elx::LIMIT_TICK_MS) return;  // 100 Hz control tick
  g_lastTick = now;
  if (dt > 50) dt = 50;  // after a long BLE send, don't jump the motion ramps

  sensors.update(dt);
  remote.update();
  app::tick(dt);       // e-stop, calibration, idle screen
  app::vm().tick();    // run block programs
  robotHost.update();  // finish pet reactions
  motion.update(dt);   // after the VM so new commands apply this tick
  sound.update();
  lights.update();
  vmlink::periodic();    // telemetry / trace

  serialChecksTick(now);
  gridcmd::tick();

  // Remote B in "My Programs": back to the games, also with the app connected (if the app's
  // Blocks page sends again, Blocks mode simply starts again).
  if (cardcode::takeLeave() || cardmagic::takeLeave() || batears::takeLeave() || roadrun::takeLeave() || (app::takeLeaveRequest() && !app::running())) {
    leave();
    return;
  }

  // Nothing running and no app: give the robot back to the games, after 3 s, or after
  // LAUNCHER_TIMEOUT_MS without input when "My Programs" was opened on the robot.
  const bool busy = app::running() || cardcode::active() || cardmagic::active() || batears::active() || roadrun::active() || app::magCalibrating() || sensors.calibrating() || g_tiltStep != TILT_OFF || g_live || gridcmd::busy();
  // Opened from the robot's menu: the app being connected does not keep it open.
  if ((vmlink::bleConnected() && !g_local) || busy) {
    g_idleSince = 0;
  } else if (!g_idleSince) {
    g_idleSince = now;
  } else {
    const uint32_t limit = g_local ? LAUNCHER_TIMEOUT_MS : 3000;
    if (now - g_idleSince >= limit && now - app::lastInputMs() >= limit) leave();
  }
}

}  // namespace blocks
