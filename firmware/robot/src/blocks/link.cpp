#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "sensor_hub.h"
#include "robot_host.h"
#include "motion.h"
#include "remote_link.h"
#include "road_runner.h"
#include "storage.h"
#include "ble_transport.h"
#include "blocks_config.h"
#include "platform.h"
#include "protocol.h"

using namespace proto;

namespace vmlink {

struct Channel {
  FrameParser parser;
  uint16_t telemetryMs = 0;
  uint32_t lastTelemetry = 0;
  bool trace = false;
  uint32_t lastTrace = 0;
  virtual void write(const uint8_t* d, size_t n) = 0;
  virtual bool up() = 0;
  virtual ~Channel() {}
};

// Home firmware: Blocks talk over Bluetooth only (the USB serial port carries
// the game firmware's log lines).
struct BleChannel : Channel {
  void write(const uint8_t* d, size_t n) override { ble::send(d, n); }
  bool up() override { return ble::connected(); }
};

static BleChannel g_ble;
static void (*g_onClose)() = nullptr;
static uint8_t g_out[MAX_PAYLOAD + 7];

static void send(Channel& ch, uint8_t type, const uint8_t* p, uint16_t n) {
  size_t len = buildFrame(type, p, n, g_out);
  ch.write(g_out, len);
}
// With child programs protected, the app link is served only while it holds a grant (app::setAppSession).
static bool scoped() { return app::profileProgramsProtected(); }
static bool programsOpen() { return !scoped() || app::appSessionGranted(); }
static void sendAll(uint8_t type, const uint8_t* p, uint16_t n) {
  if (programsOpen() && g_ble.up()) send(g_ble, type, p, n);
}
static void ack(Channel& ch, uint8_t cmd, uint16_t v = 0) {
  uint8_t p[3] = {cmd, (uint8_t)(v & 0xFF), (uint8_t)(v >> 8)};
  send(ch, ACK, p, 3);
}
static void nak(Channel& ch, uint8_t cmd, uint8_t err) {
  uint8_t p[2] = {cmd, err};
  send(ch, NAK, p, 2);
}

// ------------------------------------------------------------------ upload state
static uint8_t g_up[elx::LIMIT_MAX_PROGRAM_BYTES];
static uint16_t g_upTotal = 0, g_upGot = 0;
static uint32_t g_upCrc = 0;
static uint8_t g_upSlot = 0xFF;
static uint16_t g_upScope = 0;
// "Run now" scratch program (slot 0xFE): RAM only, kept for the child that was active at upload.
static const uint8_t SCRATCH_SLOT = 0xFE;
static uint8_t g_scratch[elx::LIMIT_MAX_PROGRAM_BYTES];
static uint16_t g_scratchLen = 0, g_scratchScope = 0;
// A scoped request answered later, when the child's store has finished.
static uint8_t g_pendCmd = 0;
static uint16_t g_pendValue = 0, g_pendScope = 0;

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }

static void sendInfo(Channel& ch) {
  uint8_t p[64] = {0};
  p[0] = ELX_FW_MAJOR;
  p[1] = ELX_FW_MINOR;
  p[2] = elx::BYTECODE_VERSION;
  wr16(p + 3, elx::LIMIT_MAX_PROGRAM_BYTES);
  p[5] = elx::LIMIT_NUM_SLOTS;
  p[6] = elx::LIMIT_MAX_SCRIPTS;
  p[7] = elx::LIMIT_MAX_VARS;
  for (int id = 0; id < 256; ++id)  // capability bitmap: which syscalls this firmware runs
    if ((elx::SYSCALL_INFO[id].flags & elx::SYSF_VALID) && RobotHost::syscallSupported((uint8_t)id))
      p[8 + id / 8] |= (uint8_t)(1u << (id % 8));
  uint32_t ev = 0;  // event bitmap: ids 0..15 at offset 40, 16..31 at offset 60
  for (int e = 0; e < 32; ++e)
    if (RobotHost::eventSupported((uint8_t)e)) ev |= (1u << e);
  wr16(p + 40, (uint16_t)(ev & 0xFFFF));
  wr16(p + 60, (uint16_t)(ev >> 16));
  p[42] = NEOPIXEL_COUNT;
  p[43] = TOUCH_PAD_COUNT;
  strncpy((char*)p + 44, ELX_FW_NAME, 15);  // name: 16 bytes at 44..59
  p[62] = (uint8_t)((scoped() ? 1 : 0) | (programsOpen() ? 2 : 0));  // feature flags (spec v1.1)
  send(ch, INFO, p, 64);
}

static void sendSlots(Channel& ch) {
  uint8_t p[1 + elx::LIMIT_NUM_SLOTS * 20] = {0};
  p[0] = elx::LIMIT_NUM_SLOTS;
  for (uint8_t s = 0; s < elx::LIMIT_NUM_SLOTS; ++s) {
    SlotInfo in = storage::slotInfo(s);
    uint8_t* e = p + 1 + s * 20;
    e[0] = s;
    e[1] = (in.used ? 1 : 0) | (app::autorunSlot() == s ? 2 : 0);
    wr16(e + 2, in.size);
    memcpy(e + 4, in.name, 16);
  }
  send(ch, SLOTS, p, sizeof p);
}

static void sendScopedSlots(Channel& ch, const app::LinkReply& r) {
  uint8_t p[1 + elx::LIMIT_NUM_SLOTS * 20 + 2] = {0};
  p[0] = elx::LIMIT_NUM_SLOTS;
  for (uint8_t s = 0; s < elx::LIMIT_NUM_SLOTS; ++s) {
    uint8_t* e = p + 1 + s * 20;
    e[0] = s;
    e[1] = r.slots[s].size ? 1 : 0;  // no autorun while programs are scoped
    wr16(e + 2, r.slots[s].size);
    memcpy(e + 4, r.slots[s].name, 16);
  }
  wr16(p + 1 + elx::LIMIT_NUM_SLOTS * 20, g_pendScope);
  send(ch, SLOTS, p, sizeof p);
}

static void sendScope(Channel& ch) {
  uint8_t p[3];
  wr16(p, app::appScope());
  p[2] = app::appScopeState();
  send(ch, SCOPE, p, 3);
}

// Scoped programs: a slot command needs a ready child, and the optional `scope` field (at `scopeAt`)
// must match. Sends the NAK and returns false otherwise.
static bool scopeOk(Channel& ch, uint8_t cmd, const uint8_t* p, uint16_t n, uint16_t scopeAt) {
  if (!scoped()) return true;
  const uint8_t state = app::appScopeState();
  if (state == 0) { nak(ch, cmd, E_NO_PROFILE); return false; }
  if (state == 2) { nak(ch, cmd, E_BUSY); return false; }
  if (n >= scopeAt + 2 && rd16(p + scopeAt) != app::appScope()) { nak(ch, cmd, E_SCOPE_CHANGED); return false; }
  return true;
}

// Starts a request on the active child's store; the reply goes out from servicePending().
static bool beginScoped(Channel& ch, uint8_t cmd, app::LinkOp op, uint8_t slot, uint16_t value,
                        const uint8_t* bytes = nullptr, size_t length = 0) {
  if (!app::linkProgramBegin(op, slot, bytes, length)) { nak(ch, cmd, E_BUSY); return false; }
  g_pendCmd = cmd;
  g_pendValue = value;
  g_pendScope = app::appScope();
  return true;
}

static void handle(void* ctx, uint8_t type, const uint8_t* p, uint16_t n) {
  Channel& ch = *static_cast<Channel*>(ctx);
  // While a scoped request is waiting for the store, only these are answered.
  if (app::linkProgramActive() && type != HELLO && type != PING && type != STOP && type != CLOSE && type != TELEMETRY && type != TRACE)
    return nak(ch, type, E_BUSY);
  switch (type) {
    case HELLO: sendInfo(ch); break;
    case PING: send(ch, PONG, p, n); break;

    case UPLOAD_BEGIN: {
      if (n < 7) return nak(ch, type, E_BAD_ARGS);
      uint8_t slot = p[0];
      uint16_t total = rd16(p + 1);
      if (slot >= elx::LIMIT_NUM_SLOTS && !(scoped() && slot == SCRATCH_SLOT)) return nak(ch, type, E_BAD_SLOT);
      if (total == 0 || total > sizeof g_up) return nak(ch, type, E_TOO_LARGE);
      if (!scopeOk(ch, type, p, n, 7)) return;
      g_upScope = app::appScope();
      g_upSlot = slot;
      g_upTotal = total;
      g_upGot = 0;
      g_upCrc = rd32(p + 3);
      ack(ch, type, 0);
      break;
    }
    case UPLOAD_CHUNK: {
      if (g_upSlot == 0xFF || n < 3) return nak(ch, type, E_BAD_SEQUENCE);
      if (scoped() && g_upScope != app::appScope()) { g_upSlot = 0xFF; return nak(ch, type, E_SCOPE_CHANGED); }
      uint16_t off = rd16(p);
      uint16_t len = (uint16_t)(n - 2);
      if (off != g_upGot) return nak(ch, type, E_BAD_SEQUENCE);  // app resends from g_upGot
      if ((uint32_t)off + len > g_upTotal) return nak(ch, type, E_TOO_LARGE);
      memcpy(g_up + off, p + 2, len);
      g_upGot = (uint16_t)(g_upGot + len);
      ack(ch, type, g_upGot);
      break;
    }
    case UPLOAD_END: {
      if (g_upSlot == 0xFF || g_upGot != g_upTotal) return nak(ch, type, E_BAD_SEQUENCE);
      if (scoped() && g_upScope != app::appScope()) { g_upSlot = 0xFF; return nak(ch, type, E_SCOPE_CHANGED); }
      uint8_t slot = g_upSlot;
      if (elx::crc32(g_up, g_upTotal) != g_upCrc) { g_upSlot = 0xFF; return nak(ch, type, E_CRC_MISMATCH); }
      elx::Program probe;
      elx::LoadError le = elx::parseProgram(g_up, g_upTotal, probe, RobotHost::syscallSupported,
                                            RobotHost::eventSupported);
      if (le != elx::LoadError::OK) { g_upSlot = 0xFF; return nak(ch, type, (uint8_t)le); }
      if (scoped() && slot == SCRATCH_SLOT) {
        if (app::runningSlot() == SCRATCH_SLOT) app::stopProgram();  // the buffer is about to change
        memcpy(g_scratch, g_up, g_upTotal);
        g_scratchLen = g_upTotal;
        g_scratchScope = app::appScope();
        g_upSlot = 0xFF;
        ack(ch, type, g_upTotal);
      } else if (scoped()) {
        // Saved to the active child; the ACK follows when the store has committed. A busy store
        // keeps the upload so the app can repeat END.
        if (!beginScoped(ch, type, app::LinkOp::Save, slot, g_upTotal, g_up, g_upTotal)) return;
        g_upSlot = 0xFF;
      } else {
        g_upSlot = 0xFF;
        if (!storage::saveSlot(slot, g_up, g_upTotal)) return nak(ch, type, E_STORAGE);
        app::slotsChanged();
        ack(ch, type, g_upTotal);
      }
      break;
    }
    case RUN: {
      if (n < 1) return nak(ch, type, E_BAD_ARGS);
      if (scoped()) {
        if (p[0] >= elx::LIMIT_NUM_SLOTS && p[0] != SCRATCH_SLOT) return nak(ch, type, E_BAD_SLOT);
        if (!scopeOk(ch, type, p, n, 1)) return;
        if (p[0] == SCRATCH_SLOT) {
          if (!g_scratchLen || g_scratchScope != app::appScope()) return nak(ch, type, E_EMPTY_SLOT);
          elx::LoadError le;
          if (!app::runScratch(g_scratch, g_scratchLen, &le)) return nak(ch, type, le == elx::LoadError::OK ? (uint8_t)E_BAD_SEQUENCE : (uint8_t)le);
          ack(ch, type, p[0]);
        } else {
          beginScoped(ch, type, app::LinkOp::Run, p[0], p[0]);
        }
        break;
      }
      if (p[0] >= elx::LIMIT_NUM_SLOTS) return nak(ch, type, E_BAD_SLOT);
      elx::LoadError le;
      if (!app::runSlot(p[0], &le)) return nak(ch, type, le == elx::LoadError::OK ? (uint8_t)E_EMPTY_SLOT : (uint8_t)le);
      ack(ch, type, p[0]);
      break;
    }
    case STOP: app::stopProgram(); ack(ch, type); break;
    case CLOSE:  // the editor closed: stop streaming and give the robot back to the menu
      ch.telemetryMs = 0;
      ch.trace = false;
      g_upSlot = 0xFF;
      if (g_onClose) g_onClose();
      ack(ch, type);
      break;
    case LIST:
      if (scoped()) {
        if (scopeOk(ch, type, p, n, 0)) beginScoped(ch, type, app::LinkOp::List, 0, 0);
        break;
      }
      sendSlots(ch);
      break;
    case DELETE_SLOT:
      if (n < 1 || p[0] >= elx::LIMIT_NUM_SLOTS) return nak(ch, type, E_BAD_SLOT);
      if (scoped()) {
        if (!scopeOk(ch, type, p, n, 1)) return;
        if (beginScoped(ch, type, app::LinkOp::Erase, p[0], p[0]) && app::runningSlot() == p[0]) app::stopProgram();
        break;
      }
      if (app::runningSlot() == p[0]) app::stopProgram();
      storage::deleteSlot(p[0]);
      if (app::autorunSlot() == p[0]) app::setAutorun(0xFF);
      app::slotsChanged();
      ack(ch, type, p[0]);
      break;
    case SET_AUTORUN:
      if (scoped()) return nak(ch, type, E_BAD_ARGS);  // no per-child autorun yet
      if (n < 1 || (p[0] != 0xFF && p[0] >= elx::LIMIT_NUM_SLOTS)) return nak(ch, type, E_BAD_SLOT);
      if (!app::setAutorun(p[0])) return nak(ch, type, E_STORAGE);
      ack(ch, type, p[0]);
      break;
    case TELEMETRY:
      if (n < 2) return nak(ch, type, E_BAD_ARGS);
      ch.telemetryMs = rd16(p);
      if (ch.telemetryMs && ch.telemetryMs < 50) ch.telemetryMs = 50;
      ack(ch, type, ch.telemetryMs);
      break;
    case TRACE:
      if (n < 1) return nak(ch, type, E_BAD_ARGS);
      ch.trace = p[0] != 0;
      ack(ch, type, ch.trace);
      break;
    case CALIBRATE:
      if (n < 1) return nak(ch, type, E_BAD_ARGS);
      if (p[0] == 1) { app::startIrCalibration(); ack(ch, type, 1); }
      else if (p[0] == 2) { app::finishIrCalibration() ? ack(ch, type, 2) : nak(ch, type, E_STORAGE); }
      else if (p[0] == 3) {
        if (app::running()) return nak(ch, type, E_BAD_SEQUENCE);
        sensors.calibrateGyro();
        ack(ch, type, 3);
      } else if (p[0] == 4) {
        app::startMagCalibration() ? ack(ch, type, 4) : nak(ch, type, E_BAD_SEQUENCE);
      } else nak(ch, type, E_BAD_ARGS);
      break;
    default:
      nak(ch, type, E_UNKNOWN_CMD);
  }
}

static void (*g_onCommand)(uint8_t type) = nullptr;

static void feedHandler(void* ctx, uint8_t type, const uint8_t* p, uint16_t n) {
  // Protected programs: HELLO, PING and STOP only, until the app link holds a grant.
  if (!programsOpen()) {
    g_upSlot = 0xFF;
    auto& ch = *static_cast<Channel*>(ctx);
    if (type == HELLO || type == PING || type == CLOSE) handle(ctx, type, p, n);
    else if (type == STOP) { app::stopProgram(); ack(ch, type); }  // a stop is always honoured
    else nak(ch, type, E_NOT_AUTHORIZED);
    return;
  }
  if (roadrun::active()) {
    // The robot menu owns this mission. The editor can observe it or stop motion.
    if (type == HELLO || type == PING || type == STOP || type == CLOSE || type == TELEMETRY || type == TRACE)
      handle(ctx, type, p, n);
    else
      nak(*static_cast<Channel*>(ctx), type, E_BUSY);
    return;
  }
  if (g_onCommand && type != CLOSE) g_onCommand(type);  // lets the glue switch the robot to Blocks mode
  handle(ctx, type, p, n);
}

// ------------------------------------------------------------------ periodic messages
static void sendTelemetry(Channel& ch) {
  const SensorState& s = sensors.state();
  uint8_t p[44] = {0};
  wr32(p, millis());
  memcpy(p + 4, s.line, 8);
  memcpy(p + 12, s.edge, 4);
  memcpy(p + 16, s.depth, 4);
  wr16(p + 20, (uint16_t)(s.distanceCm * 10));
  wr16(p + 22, (uint16_t)(int16_t)(s.pitch * 10));
  wr16(p + 24, (uint16_t)(int16_t)(s.roll * 10));
  float yaw = fmodf(s.yaw, 360.0f);
  if (yaw > 180) yaw -= 360;
  if (yaw < -180) yaw += 360;
  wr16(p + 26, (uint16_t)(int16_t)(yaw * 10));
  uint8_t touch = 0;
  for (uint8_t i = 0; i < TOUCH_PAD_COUNT; ++i) touch |= (uint8_t)(s.touch[i] << i);
  p[28] = touch;  // bit0 = TTP223
  p[29] = s.soundLevel;
  p[30] = (uint8_t)remote.joyX();
  p[31] = (uint8_t)remote.joyY();
  wr16(p + 32, remote.buttons());
  p[34] = (remote.connected() ? 1 : 0) | (s.imuOk ? 2 : 0) | (s.shaken ? 4 : 0) | (motion.guardActive() ? 8 : 0);
  p[35] = (uint8_t)(int8_t)motion.outLeft();
  p[36] = (uint8_t)(int8_t)motion.outRight();
  p[37] = (uint8_t)(int8_t)s.linePosition;
  p[38] = robotHost.mood();
  p[39] = s.batteryPct;
  wr16(p + 40, (uint16_t)(s.heading * 10));
  p[42] = s.magStrength;
  p[43] = s.magOk ? 1 : 0;
  send(ch, TELEMETRY_DATA, p, sizeof p);
}

static void sendTrace(Channel& ch) {
  elx::VM& vm = app::vm();
  uint8_t p[2 + elx::LIMIT_MAX_SCRIPTS * 3 + 1 + elx::LIMIT_MAX_VARS * 4];
  uint8_t nt = vm.numThreads();
  uint16_t k = 0;
  p[k++] = vm.running() ? 1 : 0;
  p[k++] = nt;
  for (uint8_t i = 0; i < nt; ++i) {
    const elx::Thread& t = vm.thread(i);
    p[k++] = (uint8_t)t.state;
    wr16(p + k, t.pc);  // app maps pc -> block id with the compiler's source map
    k += 2;
  }
  uint8_t nv = vm.loaded() ? vm.program().numVars : 0;
  p[k++] = nv;
  for (uint8_t v = 0; v < nv; ++v) {
    float f = vm.var(v);
    memcpy(p + k, &f, 4);
    k += 4;
  }
  send(ch, TRACE_DATA, p, k);
}

static void periodicFor(Channel& ch) {
  if (!ch.up()) return;
  uint32_t now = millis();
  if (ch.telemetryMs && now - ch.lastTelemetry >= ch.telemetryMs) {
    ch.lastTelemetry = now;
    sendTelemetry(ch);
  }
  if (ch.trace && app::running() && now - ch.lastTrace >= 100) {
    ch.lastTrace = now;
    sendTrace(ch);
  }
}

// ------------------------------------------------------------------ public API
void begin(void (*onCommand)(uint8_t type), void (*onClose)()) {
  g_onCommand = onCommand;
  g_onClose = onClose;
}

// Answers a scoped request once the child's store has finished.
static void servicePending() {
  app::LinkReply r;
  if (!app::linkProgramPoll(r)) return;
  if (!programsOpen() || !g_ble.up()) return;  // the link left meanwhile
  switch (r.outcome) {
    case app::LinkOutcome::Ok:
      if (g_pendCmd == LIST) sendScopedSlots(g_ble, r);
      else ack(g_ble, g_pendCmd, g_pendValue);
      return;
    case app::LinkOutcome::Empty: return nak(g_ble, g_pendCmd, E_EMPTY_SLOT);
    case app::LinkOutcome::Rejected:
      return nak(g_ble, g_pendCmd, app::appScope() != g_pendScope ? E_SCOPE_CHANGED : E_BAD_SEQUENCE);
    case app::LinkOutcome::Storage: return nak(g_ble, g_pendCmd, E_STORAGE);
    case app::LinkOutcome::LoadError: return nak(g_ble, g_pendCmd, (uint8_t)r.loadError);
  }
}

void poll() {
  uint8_t buf[128];
  size_t n;
  while ((n = ble::read(buf, sizeof buf)) > 0)
    for (size_t i = 0; i < n; ++i) g_ble.parser.feed(buf[i], feedHandler, static_cast<Channel*>(&g_ble));
  servicePending();
  static bool wasOpen = false;
  static uint16_t sentScope = 0;
  static uint8_t sentState = 0xFF;
  const bool open = programsOpen();
  if (ble::takeDisconnectEvent() || (wasOpen && !open)) {  // a phone that left, or a revoked grant: stop streaming
    g_upSlot = 0xFF;
    g_scratchLen = 0;
    g_ble.telemetryMs = 0;
    g_ble.trace = false;
    sentState = 0xFF;
  }
  wasOpen = open;
  if (scoped()) {
    if (g_scratchLen && g_scratchScope != app::appScope()) g_scratchLen = 0;  // another child
    // Tell a granted link which child is active, on grant and on every change.
    if (open && g_ble.up() && (app::appScope() != sentScope || app::appScopeState() != sentState)) {
      sentScope = app::appScope();
      sentState = app::appScopeState();
      sendScope(g_ble);
    }
  }
}

void periodic() {
  periodicFor(g_ble);
}

void notifyStatus() {
  uint8_t p[3] = {(uint8_t)(app::running() ? 1 : 0), app::runningSlot(), (uint8_t)app::vm().lastError()};
  sendAll(proto::STATUS, p, 3);
}

void reportError(elx::VmError e, uint8_t script, uint16_t pc) {
  uint8_t p[4] = {(uint8_t)e, script, (uint8_t)(pc & 0xFF), (uint8_t)(pc >> 8)};
  sendAll(proto::ERROR, p, 4);
}

bool bleConnected() { return g_ble.up(); }

}  // namespace vmlink
