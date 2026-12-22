#include "grid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "blocks_config.h"
#include "face.h"
#include "grid_step.h"
#include "motion.h"
#include "platform.h"
#include "sensor_hub.h"
#include "storage.h"

namespace gridcmd {

struct Cal {
  uint8_t magic = 0xD2;
  uint8_t speedPct = GRID_SPEED_DEFAULT;  // the speed the run was measured at; gridstep drives at it
  uint16_t reserved = 0;
  float mmPerS = 0;               // 0 = speed not calibrated
  float trimMm = 0;
};
static const char* const kPath = "/gridcal.bin";
static Cal g_cal;
static grid::Nav g_nav;
static bool g_navKnown = true;  // false after a failed / stopped step until gridreset / gridplace

enum Job : uint8_t { NONE, STEP, SPEED_RUN, TURN_LEFT, TURN_RIGHT };
static Job g_job = NONE;
static uint32_t g_token = 0;
static bool g_lineCal = false;
static uint8_t g_runPct = GRID_SPEED_DEFAULT;  // speed of the running speed run

static const uint8_t kLineCh[8] = IR_LINE_CHANNELS;

static bool save(const Cal& c) { return storage::saveBlob(kPath, &c, sizeof c); }

void begin() {
  Cal c;
  if (storage::loadBlob(kPath, &c, sizeof c) && c.magic == 0xD2) {
    if (c.speedPct < GRID_SPEED_MIN || c.speedPct > GRID_SPEED_MAX) c.speedPct = GRID_SPEED_DEFAULT, c.mmPerS = 0;
    if (c.mmPerS < GRID_MMPS_MIN || c.mmPerS > GRID_MMPS_MAX) c.mmPerS = 0;
    if (c.trimMm > GRID_TRIM_MAX_MM || c.trimMm < -GRID_TRIM_MAX_MM) c.trimMm = 0;
    g_cal = c;
  }
  Serial.printf("[Grid] %s (speed %.1f mm/s, trim %.0f mm)\n",
                g_cal.mmPerS > 0 ? "calibrated" : "not calibrated, run CALIBRATE_GRID", g_cal.mmPerS, g_cal.trimMm);
}

static void printState() {
  Serial.printf("GRID square %u heading %s%s | speed %.1f mm/s at %d%% | trim %.0f mm | %s\n", g_nav.square,
                grid::headingName(g_nav.heading), g_navKnown ? "" : " (not sure: gridreset or gridplace)",
                g_cal.mmPerS, g_cal.speedPct, g_cal.trimMm, g_cal.mmPerS > 0 ? "calibrated" : "speed not calibrated");
}

static void showSquare(const char* big) {
  char small[24];
  snprintf(small, sizeof small, "square %u, %s", g_nav.square, grid::headingName(g_nav.heading));
  face.message(big, small);
}

uint8_t kind(const char* line) {
  if (!strcmp(line, "grid?")) return 2;
  if (!strncmp(line, "gridcal ", 8) || !strcmp(line, "gridstep") || !strncmp(line, "gridturn ", 9) ||
      !strncmp(line, "gridtrim ", 9) || !strncmp(line, "gridplace ", 10) || !strcmp(line, "gridreset") ||
      !strcmp(line, "gridstop"))
    return 1;
  return 0;
}

bool busy() { return g_job != NONE || g_lineCal; }

bool stepParams(float* mmPerS, float* trimMm, uint8_t* speedPct) {
  *mmPerS = g_cal.mmPerS;
  *trimMm = g_cal.trimMm;
  *speedPct = g_cal.speedPct;
  return g_cal.mmPerS > 0;
}

static void lineCalDone() {
  const IrCalibration& scan = sensors.calibrationScan();
  char bad[40] = "";
  for (uint8_t i = 0; i < 8; ++i) {
    const uint8_t ch = kLineCh[i];
    if (!(scan.black[ch] > scan.white[ch] + 200)) {
      char n[6];
      snprintf(n, sizeof n, "%s%u", bad[0] ? "," : "", i + 1);
      strncat(bad, n, sizeof bad - strlen(bad) - 1);
    }
  }
  const bool saved = app::finishIrCalibration();  // keeps the old values of sensors that saw no contrast
  g_lineCal = false;
  for (uint8_t i = 0; i < 8; ++i) {
    const uint8_t ch = kLineCh[i];
    Serial.printf("GRIDCAL LINE sensor %u (ch %u) white %u black %u\n", i + 1, ch, scan.white[ch], scan.black[ch]);
  }
  if (!saved) Serial.println("GRIDCAL LINE FAILED could not save");
  else if (bad[0]) Serial.printf("GRIDCAL LINE FAILED sensors %s saw no black line (others saved)\n", bad);
  else Serial.println("GRIDCAL LINE OK (saved)");
  app::showIdle();
}

void run(const char* line) {
  if (!strcmp(line, "grid?")) {
    printState();
    return;
  }
  if (!strcmp(line, "gridstop")) {
    if (g_job != NONE) motion.stop();  // tick() reports it
    else Serial.println("GRID STOPPED");
    return;
  }
  if (g_job != NONE) {
    Serial.println("GRID BUSY (send gridstop first)");
    return;
  }
  if (!strcmp(line, "gridcal line start")) {
    g_lineCal = true;
    app::startIrCalibration();
    face.message("Grid lines", "slide over line");
    Serial.println("GRIDCAL LINE START: slide ELXIE slowly by hand across a black line and onto white (all 8 sensors), then send: gridcal line done");
    return;
  }
  if (!strcmp(line, "gridcal line done")) {
    if (!g_lineCal) Serial.println("GRIDCAL LINE FAILED send gridcal line start first");
    else lineCalDone();
    return;
  }
  if (g_lineCal) {
    Serial.println("GRID BUSY line calibration (send gridcal line done)");
    return;
  }
  if (!strcmp(line, "gridcal speed") || !strncmp(line, "gridcal speed ", 14)) {
    unsigned pct = GRID_SPEED_DEFAULT;
    if (line[13] == ' ' && (sscanf(line + 14, "%u", &pct) != 1 || pct < GRID_SPEED_MIN || pct > GRID_SPEED_MAX)) {
      Serial.printf("GRIDCAL SPEED FAILED use gridcal speed [%d-%d] (%%, default %d)\n", GRID_SPEED_MIN, GRID_SPEED_MAX,
                    GRID_SPEED_DEFAULT);
      return;
    }
    g_runPct = (uint8_t)pct;
    g_nav.reset();  // the run starts on the START pad below square 14, facing up
    g_navKnown = true;
    g_token = motion.gridStep(0, 0, true, g_runPct);
    g_job = SPEED_RUN;
    face.message("Grid speed", "driving 3 squares");
    Serial.printf("GRIDCAL SPEED START from the START pad facing up: %d run-up + %d timed lines at %d%%\n",
                  GRID_CAL_RUNUP_LINES, GRID_CAL_LINES, g_runPct);
    return;
  }
  if (!strncmp(line, "gridtrim ", 9)) {
    const char* arg = line + 9;
    Cal c = g_cal;
    if (!strcmp(arg, "reset")) {
      c.trimMm = 0;
    } else {
      char* end = nullptr;
      const float past = strtof(arg, &end);
      if (end == arg) {
        Serial.println("GRIDTRIM FAILED use gridtrim <mm past the centre, negative = short> | reset");
        return;
      }
      c.trimMm -= past;
      if (c.trimMm > GRID_TRIM_MAX_MM) c.trimMm = GRID_TRIM_MAX_MM;
      if (c.trimMm < -GRID_TRIM_MAX_MM) c.trimMm = -GRID_TRIM_MAX_MM;
    }
    if (!save(c)) {
      Serial.println("GRIDTRIM FAILED could not save");
      return;
    }
    g_cal = c;
    Serial.printf("GRIDTRIM OK trim %.0f mm (limit +-%d)\n", g_cal.trimMm, GRID_TRIM_MAX_MM);
    return;
  }
  if (!strcmp(line, "gridreset")) {
    g_nav.reset();
    g_navKnown = true;
    showSquare("Grid");
    printState();
    return;
  }
  if (!strncmp(line, "gridplace ", 10)) {
    unsigned sq = 0;
    char dir[8] = "";
    static const char* const kDir[4] = {"up", "right", "down", "left"};
    int h = -1;
    if (sscanf(line + 10, "%u %7s", &sq, dir) == 2)
      for (int i = 0; i < 4; ++i)
        if (!strcmp(dir, kDir[i])) h = i;
    if (sq < 1 || sq > GRID_SIZE * GRID_SIZE || h < 0) {
      Serial.println("GRIDPLACE FAILED use gridplace <1-16> <up|right|down|left>");
      return;
    }
    g_nav.square = (uint8_t)sq;
    g_nav.heading = (uint8_t)h;
    g_navKnown = true;
    showSquare("Grid");
    printState();
    return;
  }
  if (!strcmp(line, "gridstep")) {
    if (!(g_cal.mmPerS > 0)) {
      Serial.println("GRID STEP FAILED not calibrated (run gridcal speed)");
      return;
    }
    if (g_navKnown && !g_nav.ahead()) {
      face.message("Oops!", "off the mat");
      Serial.printf("GRID OFF MAT square %u heading %s: not moving\n", g_nav.square, grid::headingName(g_nav.heading));
      return;
    }
    g_token = motion.gridStep(g_cal.mmPerS, g_cal.trimMm, false, g_cal.speedPct);
    g_job = STEP;
    return;
  }
  if (!strcmp(line, "gridturn left") || !strcmp(line, "gridturn right")) {
    const bool left = line[9] == 'l';
    g_token = motion.turn(left, GRID_TURN_DEG);
    g_job = left ? TURN_LEFT : TURN_RIGHT;
    return;
  }
  Serial.println("GRID FAILED unknown command (gridcal line start|done, gridcal speed, gridstep, gridturn left|right, gridtrim <mm>|reset, gridplace, gridreset, grid?, gridstop)");
}

// Diagnostics, printed before the OK / FAILED line so CALIBRATE_GRID shows them.
static void printLines(const grid::Step& st, bool speedRun) {
  for (uint8_t i = 0; i < st.lineEvents(); ++i) {
    const grid::LineEvent& e = st.lineEvent(i);
    const bool runup = speedRun && i < GRID_CAL_RUNUP_LINES;
    Serial.printf("GRIDLINE %u at %lu ms, %u of 8 sensors black%s\n", i + 1, (unsigned long)e.ms, e.sensors,
                  runup ? " (run-up, not timed)" : "");
  }
  if (speedRun) {
    for (uint8_t g = 0; g + 1 < GRID_CAL_LINES; ++g) {
      const float v = st.gapMmPerS(g);
      if (v > 0) Serial.printf("GRIDGAP %u: %.1f mm/s\n", g + 1, v);
    }
    if (st.result() == grid::UNEVEN || st.result() == grid::OK)
      Serial.printf("GRIDGAP gaps differ %.1f%% (limit %d%%)\n", st.gapSpreadPct(), GRID_CAL_MAX_SPREAD_PCT);
    const float g1 = st.gapMmPerS(0), g2 = st.gapMmPerS(1);
    if (st.result() == grid::UNEVEN && g1 > 0 && g2 > g1)
      Serial.printf("GRIDGAP speed still rising: lower the speed (gridcal speed %d) or start further back on the pad\n",
                    st.speedPct() > GRID_SPEED_MIN + 5 ? st.speedPct() - 5 : GRID_SPEED_MIN);
  } else if (st.lineWidthMm() > 0) {
    Serial.printf("GRIDLINE width %.0f mm\n", st.lineWidthMm());
  }
}

void tick() {
  if (g_job == NONE || !motion.done(g_token)) return;
  const Job job = g_job;
  g_job = NONE;
  if (job == TURN_LEFT || job == TURN_RIGHT) {
    g_nav.turn(job == TURN_LEFT);
    showSquare("Grid");
    Serial.printf("GRID TURN OK heading %s\n", grid::headingName(g_nav.heading));
    return;
  }
  const grid::Step& st = motion.gridState();
  const char* what = job == SPEED_RUN ? "GRIDCAL SPEED" : "GRID STEP";
  printLines(st, job == SPEED_RUN);
  if (st.running() || st.result() != grid::OK) {
    // Stopped from outside (lifted, tilted, edge, gridstop) or the step failed: position unknown.
    g_navKnown = false;
    face.message("Grid", "put me back");
    Serial.printf("%s FAILED %s. Put ELXIE back on a square centre, then gridreset or gridplace\n", what,
                  st.running() ? "stopped (lifted / edge / gridstop)" : grid::resultName(st.result()));
    return;
  }
  if (job == SPEED_RUN) {
    Cal c = g_cal;
    c.mmPerS = st.mmPerS();
    c.speedPct = g_runPct;
    c.trimMm = c.speedPct == g_cal.speedPct ? c.trimMm : 0;  // a trim found at another speed doesn't apply
    g_nav.square = 2;  // 14 -> 10 -> 6 -> 2
    g_navKnown = true;
    if (!save(c)) {
      Serial.println("GRIDCAL SPEED FAILED could not save");
      return;
    }
    g_cal = c;
    showSquare("Grid speed OK");
    Serial.printf("GRIDCAL SPEED OK %.1f mm/s at %d%% (gaps differ %.1f%%), now on square %u\n", g_cal.mmPerS,
                  g_cal.speedPct, st.gapSpreadPct(), g_nav.square);
    return;
  }
  if (g_navKnown) g_nav.forward();
  showSquare("Grid");
  Serial.printf("GRID STEP OK square %u heading %s line %.0f mm\n", g_nav.square, grid::headingName(g_nav.heading),
                st.lineWidthMm());
}

}  // namespace gridcmd
