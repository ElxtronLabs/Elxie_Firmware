#include "card_reader.h"

#include <stdio.h>
#include <string.h>

#include "blocks_config.h"
#include "esp_rom_sys.h"
#include "platform.h"
#include "storage.h"

namespace cards {

// Slot sensors in CARD_CHANNELS order. Thresholds and raw readings are per sensor. Which
// cell a sensor reads depends on the robot: normally sensor i reads cell i (b0..P), but on a
// robot whose slot is built mirror-image (first seen on robot ..16:FB:C8, 22 Dec 2026)
// sensor i reads cell 5 - i. "calcard orient" with the Forward card finds out and saves it.
static const uint8_t kCh[NUM_CELLS] = CARD_CHANNELS;
static const char* const kNames[16] = {"?",          "GO",   "STOP", "Forward", "Back",   "Turn left",
                                       "Turn right", "Spin", "Wait", "Beep",    "Lights", "Happy",
                                       "Owl",        "Turtle", "Oops", "Clear"};

struct Cal {
  uint8_t magic = 0xC7;  // 0xC6 = old midpoint calibration (ignored: it set the line too high)
  uint8_t mirrored = 0;  // 1 = this robot's slot reads the strip in reverse (was "reserved", always 0)
  uint16_t threshold[NUM_CELLS];
};
static Cal g_cal;

static bool g_calLoaded = false;   // thresholds come from a calibration (not the defaults)
static uint16_t g_raw[NUM_CELLS];   // per sensor (CARD_CHANNELS order)
static uint8_t g_sensors = 0;       // last read, bit i = sensor i sees white
static uint8_t g_cells = 0;         // last read as cells (bit i = cell i white)
static uint8_t g_candidate = 0;     // pattern being debounced
static uint32_t g_candidateAt = 0;
static uint8_t g_stable = 0;        // debounced pattern (0 = empty slot)
static bool g_armed = true;         // slot was empty since the last card
static int8_t g_event = NONE;
static uint32_t g_nextPoll = 0;
static bool g_initialScanReady = false;
static bool g_sampled = false;
static uint32_t g_firstPoll = 0;
static bool g_badReported = false;  // INVALID already sent for the pattern in the slot

// Calibration: measure the empty slot, the all-white card and the all-black card (1 s each),
// then put each cell's white/black line CARD_WHITE_FRACTION of the way from white to the
// darker-looking of "black card" and "empty slot" (black cells next to white ones and the
// empty slot read much lighter than the black card).
enum Ref : uint8_t { REF_EMPTY, REF_WHITE, REF_BLACK, REF_COUNT };
static const char* const kRefName[REF_COUNT] = {"EMPTY", "WHITE", "BLACK"};
static const char* const kRefArg[REF_COUNT] = {"empty", "white", "black"};
static const char* const kCellName[NUM_CELLS] = {"b0", "b1", "b2", "b3", "b4", "P"};
static uint16_t g_ref[REF_COUNT][NUM_CELLS];
static bool g_haveRef[REF_COUNT] = {false, false, false};
static int8_t g_measuring = -1;     // Ref being measured, -1 = none
static uint32_t g_measureEnd = 0;
static uint32_t g_calSum[NUM_CELLS];
static uint16_t g_calN = 0;
static uint8_t g_timedStep = 0;     // "calcards" (serial monitor): 1..3, 0 = off
static uint32_t g_timedAt = 0;
static bool g_live = false;
static uint32_t g_liveAt = 0;
// IR test page (tools/dashboards/ir-test): all 16 mux channels, 20 times a second
static bool g_irStream = false;
static uint32_t g_irStreamAt = 0;
static const uint32_t kIrStreamMs = 50;
static const uint32_t kMeasureMs = 1000;
static const uint32_t kTimedStepMs = 5000;  // serial-monitor calcards: time to set each card

static bool calibrating() { return g_measuring >= 0 || g_timedStep; }

// Sensor index that reads cell c (0 = b0 .. 5 = P) on this robot.
static uint8_t sensorOf(uint8_t c) { return g_cal.mirrored ? (uint8_t)(NUM_CELLS - 1 - c) : c; }
static uint8_t reverseBits(uint8_t v) {
  uint8_t r = 0;
  for (uint8_t i = 0; i < NUM_CELLS; ++i)
    if (v & (1u << i)) r |= (uint8_t)(1u << (NUM_CELLS - 1 - i));
  return r;
}
static uint8_t sensorsToCells(uint8_t sensors) { return g_cal.mirrored ? reverseBits(sensors) : sensors; }

const char* name(uint8_t code) { return code < 16 ? kNames[code] : "?"; }

static uint16_t readChannel(uint8_t ch) {
  hal::pinWrite(PIN_MUX_S0, ch & 1);
  hal::pinWrite(PIN_MUX_S1, (ch >> 1) & 1);
  hal::pinWrite(PIN_MUX_S2, (ch >> 2) & 1);
  hal::pinWrite(PIN_MUX_S3, (ch >> 3) & 1);
  esp_rom_delay_us(CARD_SETTLE_US);
  (void)hal::adcRead(PIN_MUX_SIG);  // first sample after switching can carry the previous channel
  return (uint16_t)hal::adcRead(PIN_MUX_SIG);
}

static bool isWhite(uint8_t i, uint16_t raw) {
  // IR_DARK_IS_HIGH: raw is low on a white (reflecting) cell
  return IR_DARK_IS_HIGH ? raw < g_cal.threshold[i] : raw > g_cal.threshold[i];
}

void begin() {
  g_initialScanReady = false;
  g_sampled = false;
  for (uint8_t i = 0; i < NUM_CELLS; ++i) g_cal.threshold[i] = CARD_DEFAULT_THRESHOLD;
  Cal c;
  const bool loaded = storage::loadBlob("/cardcal.bin", &c, sizeof c) && c.magic == 0xC7;
  if (loaded) {
    if (c.mirrored > 1) c.mirrored = 0;
    g_cal = c;
  }
  g_calLoaded = loaded;
  Serial.printf("[Cards] reader ready (thresholds %s, slot %s)\n", loaded ? "calibrated" : "default, run CALIBRATE_CARDS",
                g_cal.mirrored ? "mirrored" : "normal");
}

static void startMeasure(Ref r) {
  g_measuring = (int8_t)r;
  g_measureEnd = millis() + kMeasureMs;
  memset(g_calSum, 0, sizeof g_calSum);
  g_calN = 0;
}

// Uses the three measurements; prints CALCARDS OK / FAILED and saves on success.
static bool calSave() {
  for (uint8_t r = 0; r < REF_COUNT; ++r)
    if (!g_haveRef[r]) {
      Serial.printf("CALCARDS FAILED: measure the %s slot/card first\n", kRefName[r]);
      return false;
    }
  Cal c;
  c.mirrored = g_cal.mirrored;  // the slot direction is kept (calcard orient sets it)
  for (uint8_t i = 0; i < NUM_CELLS; ++i) {
    // in "darkness" units: higher = darker, whichever way the sensor is wired
    auto dark = [](int raw) { return IR_DARK_IS_HIGH ? raw : 4095 - raw; };
    const int w = dark(g_ref[REF_WHITE][i]);
    const int d = min(dark(g_ref[REF_BLACK][i]), dark(g_ref[REF_EMPTY][i]));
    if (d - w < CARD_MIN_CONTRAST) {
      Serial.printf("CALCARDS FAILED ch %u: white %u, black %u, empty %u - white and black too close. "
                    "Push the card fully in, check the sensor isn't blocked.\n",
                    kCh[i], g_ref[REF_WHITE][i],
                    g_ref[REF_BLACK][i], g_ref[REF_EMPTY][i]);
      return false;
    }
    c.threshold[i] = (uint16_t)dark(w + (int)((d - w) * CARD_WHITE_FRACTION));
  }
  const bool saved = storage::saveBlob("/cardcal.bin", &c, sizeof c);
  if (saved) {  // keep the old lines if the write failed
    g_cal = c;
    g_calLoaded = true;
  }
  Serial.printf("CALCARDS OK thresholds ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u%s\n", kCh[0],
                c.threshold[0], kCh[1], c.threshold[1], kCh[2], c.threshold[2], kCh[3], c.threshold[3], kCh[4],
                c.threshold[4], kCh[5], c.threshold[5], saved ? " (saved)" : " (NOT SAVED)");
  return saved;
}

static const char* const kTimedPrompt[] = {"", "leave the slot EMPTY", "put in the ALL-WHITE calibration card",
                                           "put in the ALL-BLACK calibration card"};

static void calTick(uint32_t now) {
  if (g_measuring >= 0) {
    for (uint8_t i = 0; i < NUM_CELLS; ++i) g_calSum[i] += g_raw[i];
    g_calN++;
    if ((int32_t)(now - g_measureEnd) < 0) return;
    const Ref r = (Ref)g_measuring;
    g_measuring = -1;
    for (uint8_t i = 0; i < NUM_CELLS; ++i) g_ref[r][i] = (uint16_t)(g_calSum[i] / (g_calN ? g_calN : 1));
    g_haveRef[r] = true;
    const uint16_t* v = g_ref[r];
    Serial.printf("CALCARDS %s ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u\n", kRefName[r], kCh[0], v[0],
                  kCh[1], v[1], kCh[2], v[2], kCh[3], v[3], kCh[4], v[4], kCh[5], v[5]);
    if (g_timedStep) {  // serial-monitor calcards: next step
      if (g_timedStep == 3) {
        g_timedStep = 0;
        calSave();
      } else {
        g_timedStep++;
        g_timedAt = now;
        Serial.printf("CALCARDS STEP %u: %s (5 s)\n", g_timedStep, kTimedPrompt[g_timedStep]);
      }
    }
    return;
  }
  if (g_timedStep && now - g_timedAt >= kTimedStepMs - kMeasureMs) startMeasure((Ref)(g_timedStep - 1));
}

static void logCells(uint8_t cells, bool ok, uint8_t code) {
  Serial.printf("[Cards] slot reads b0..P %c%c%c%c%c%c -> %s %u %s\n", (cells & 1) ? 'W' : 'B', (cells & 2) ? 'W' : 'B',
                (cells & 4) ? 'W' : 'B', (cells & 8) ? 'W' : 'B', (cells & 16) ? 'W' : 'B', (cells & 32) ? 'W' : 'B',
                ok ? "code" : "BAD PARITY", code, ok ? name(code) : "");
}

void poll(uint32_t now) {
  if ((int32_t)(now - g_nextPoll) < 0) return;
  g_nextPoll = now + CARD_POLL_MS;

  uint8_t sensors = 0;
  for (uint8_t i = 0; i < NUM_CELLS; ++i) {
    g_raw[i] = readChannel(kCh[i]);
    if (isWhite(i, g_raw[i])) sensors |= (uint8_t)(1u << i);
  }
  g_sensors = sensors;
  const uint8_t cells = sensorsToCells(sensors);
  g_cells = cells;

  if (!g_sampled) {
    g_sampled = true;
    g_firstPoll = now;
    g_candidateAt = now;
  }
  if (cells != g_candidate) {
    g_candidate = cells;
    g_candidateAt = now;
  } else if (cells != g_stable && now - g_candidateAt >= CARD_DEBOUNCE_MS) {
    g_stable = cells;
    g_badReported = false;
    if (cells == 0) {
      g_armed = true;  // slot empty: the next card counts
    } else if (g_armed && !calibrating()) {
      bool ok;
      const uint8_t code = cellsToCode(cells, &ok);
      if (ok) {  // a bad read keeps the slot armed: pushing the card in properly still counts
        g_armed = false;
        g_event = (int8_t)code;
      }
      logCells(cells, ok, code);
    }
  }
  if (now - g_candidateAt >= CARD_DEBOUNCE_MS || now - g_firstPoll >= CARD_BAD_READ_MS)
    g_initialScanReady = true;

  // A card that still reads wrong after a while: tell the child once (try again)
  if (g_armed && g_stable != 0 && g_stable == g_candidate && !g_badReported && !calibrating() &&
      now - g_candidateAt >= CARD_BAD_READ_MS) {
    g_badReported = true;
    g_event = INVALID;
  }

  if (calibrating()) calTick(now);
  if (g_irStream && (int32_t)(now - g_irStreamAt) >= 0) {
    // "IR v0,...,v15 cells code": raw ADC of mux channels 0..15, the slot cells b0..P
    // (W/B against the saved lines), and the decoded card (code, "-" empty, "x" bad)
    g_irStreamAt = now + kIrStreamMs;
    char buf[140];
    int n = snprintf(buf, sizeof buf, "IR ");
    for (uint8_t ch = 0; ch < 16; ++ch)
      n += snprintf(buf + n, sizeof buf - n, ch ? ",%u" : "%u", (unsigned)readChannel(ch));
    bool ok;
    const uint8_t code = cellsToCode(cells, &ok);
    char cs[NUM_CELLS + 1];
    for (uint8_t i = 0; i < NUM_CELLS; ++i) cs[i] = (cells >> i) & 1 ? 'W' : 'B';
    cs[NUM_CELLS] = 0;
    if (cells == 0) snprintf(buf + n, sizeof buf - n, " %s -", cs);
    else if (!ok) snprintf(buf + n, sizeof buf - n, " %s x", cs);
    else snprintf(buf + n, sizeof buf - n, " %s %u", cs, (unsigned)code);
    Serial.println(buf);
  }
  if (g_live && (int32_t)(now - g_liveAt) >= 0) {
    g_liveAt = now + 250;
    bool ok;
    uint8_t code = cellsToCode(cells, &ok);
    char line[160];
    int n = snprintf(line, sizeof line, "CARD");
    for (int c = NUM_CELLS - 1; c >= 0; --c) {  // P b4 b3 b2 b1 b0, each with the sensor that reads it
      const uint8_t si = sensorOf((uint8_t)c);
      n += snprintf(line + n, sizeof line - n, " %s(ch%u)=%u%c", kCellName[c], kCh[si], g_raw[si],
                    (cells >> c) & 1 ? 'W' : 'B');
    }
    Serial.printf("%s | ", line);
    if (cells == 0) Serial.println("empty");
    else if (!ok) Serial.println("bad parity");
    else Serial.printf("code %u %s\n", code, name(code));
  }
}

int8_t takeEvent() {
  int8_t e = g_event;
  g_event = NONE;
  return e;
}

bool initialScanReady() { return g_initialScanReady; }

bool slotEmpty() { return g_stable == 0; }

// "calcard orient": the Forward card is in the slot. Its strip is W W B B B W (b0..P); read the
// other way round it is W B B B W W, which is a different valid code (17), so the two can't be
// confused. Saves the slot direction with the thresholds.
static void calOrient(uint32_t now) {
  if (!g_calLoaded) {
    Serial.println("CALCARDS ORIENT FAILED: calibrate first (calcard empty / white / black / save)");
    return;
  }
  if (g_sensors == 0 || g_candidate != g_cells || now - g_candidateAt < CARD_DEBOUNCE_MS) {
    Serial.println("CALCARDS ORIENT FAILED: put the Forward card fully in and hold it still, then try again");
    return;
  }
  const uint8_t forward = codeToCells(CARD_FORWARD);
  uint8_t mirrored;
  if (g_sensors == forward) mirrored = 0;
  else if (g_sensors == reverseBits(forward)) mirrored = 1;
  else {
    char got[NUM_CELLS + 1];
    for (uint8_t i = 0; i < NUM_CELLS; ++i) got[i] = (g_sensors >> i) & 1 ? 'W' : 'B';
    got[NUM_CELLS] = 0;
    Serial.printf("CALCARDS ORIENT FAILED: sensors read %s (ch%u first), Forward reads WWBBBW (normal) or WBBBWW "
                  "(mirrored). Is it the Forward card, pushed fully in?\n", got, kCh[0]);
    return;
  }
  Cal c = g_cal;
  c.mirrored = mirrored;
  if (!storage::saveBlob("/cardcal.bin", &c, sizeof c)) {
    Serial.println("CALCARDS ORIENT FAILED: could not save");
    return;
  }
  g_cal = c;
  g_candidate = g_stable = g_cells = sensorsToCells(g_sensors);  // the card in the slot, in the new direction
  g_candidateAt = now;
  g_armed = false;  // it doesn't count as a play; taking it out arms the slot again
  Serial.printf("CALCARDS ORIENT OK slot %s (saved)\n", mirrored ? "mirrored" : "normal");
}

bool serialCommand(const char* line) {
  if (!strcmp(line, "cardtest")) {
    g_live = !g_live;
    g_liveAt = 0;
    Serial.println(g_live ? "CARDTEST ON (send cardtest again to stop). W = white cell, B = black"
                          : "CARDTEST OFF");
    return true;
  }
  if (!strcmp(line, "calcards")) {  // serial monitor: timed, 3 steps of 5 s
    for (bool& h : g_haveRef) h = false;
    g_measuring = -1;
    g_timedStep = 1;
    g_timedAt = millis();
    Serial.printf("CALCARDS STEP 1: %s (5 s)\n", kTimedPrompt[1]);
    return true;
  }
  // CALIBRATE_CARDS.bat: "calcard empty" / "calcard white" / "calcard black" measure 1 s
  // each (CALCARDS <NAME> ... when done), "calcard save" works out the lines and saves.
  if (!strncmp(line, "calcard ", 8)) {
    const char* arg = line + 8;
    g_timedStep = 0;
    if (!strcmp(arg, "save")) {
      calSave();
      return true;
    }
    for (uint8_t r = 0; r < REF_COUNT; ++r)
      if (!strcmp(arg, kRefArg[r])) {
        startMeasure((Ref)r);
        return true;
      }
    if (!strcmp(arg, "orient")) {
      calOrient(millis());
      return true;
    }
    Serial.println("CALCARDS FAILED: use calcard empty | white | black | save | orient");
    return true;
  }
  if (!strcmp(line, "irstream on") || !strcmp(line, "irstream off")) {
    g_irStream = line[10] == 'n';
    g_irStreamAt = 0;
    Serial.println(g_irStream ? "IRSTREAM ON" : "IRSTREAM OFF");
    return true;
  }
  if (!strcmp(line, "irinfo?")) {  // the channel map the IR test page draws
    static const uint8_t line_[8] = IR_LINE_CHANNELS;
    Serial.printf("IRINFO line %u,%u,%u,%u,%u,%u,%u,%u corner %u,%u card %u,%u,%u,%u,%u,%u thr %u,%u,%u,%u,%u,%u\n",
                  line_[0], line_[1], line_[2], line_[3], line_[4], line_[5], line_[6], line_[7], 9, 15,
                  kCh[sensorOf(0)], kCh[sensorOf(1)], kCh[sensorOf(2)], kCh[sensorOf(3)], kCh[sensorOf(4)],
                  kCh[sensorOf(5)], g_cal.threshold[sensorOf(0)], g_cal.threshold[sensorOf(1)],
                  g_cal.threshold[sensorOf(2)], g_cal.threshold[sensorOf(3)], g_cal.threshold[sensorOf(4)],
                  g_cal.threshold[sensorOf(5)]);  // card channels and lines in cell order b0..P
    return true;
  }
  if (!strcmp(line, "cards?")) {
    Serial.printf("CARDS thresholds ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u, ch%u %u | %s | slot %s\n", kCh[0],
                  g_cal.threshold[0], kCh[1], g_cal.threshold[1], kCh[2], g_cal.threshold[2], kCh[3], g_cal.threshold[3],
                  kCh[4], g_cal.threshold[4], kCh[5], g_cal.threshold[5], g_calLoaded ? "calibrated" : "default",
                  g_cal.mirrored ? "mirrored" : "normal");
    return true;
  }
  return false;
}

}  // namespace cards
