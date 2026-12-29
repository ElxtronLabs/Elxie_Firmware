#include "card_coding.h"

#include <stdio.h>

#include "app.h"
#include "blocks_config.h"
#include "card_program.h"
#include "card_reader.h"
#include "face.h"
#include "lights.h"
#include "motion.h"
#include "platform.h"
#include "remote_link.h"
#include "sensor_hub.h"
#include "sound.h"

namespace cardcode {

enum Mode : uint8_t { OFF, CODING };
static Mode g_mode = OFF;
static uint8_t g_steps[CARD_MAX_STEPS];
static uint8_t g_count = 0;
static uint8_t g_image[elx::LIMIT_MAX_PROGRAM_BYTES];  // the VM runs from here: must stay alive
static uint32_t g_until = 0;      // redraw the step screen at
static bool g_redraw = false;
static bool g_leave = false;
static bool g_ran = false;        // we started a program and it hasn't ended yet
static bool g_stopCard = false;   // gives STOP priority over a run press in the same tick
static bool g_prevTouch = true;   // a press that began before the mode doesn't count
static bool g_ignorePress = true;
static bool g_prevA = true, g_prevB = true;  // remote buttons (held when opening = not counted)

bool active() { return g_mode != OFF; }

bool takeLeave() {
  bool r = g_leave;
  g_leave = false;
  return r;
}

static void later(uint32_t ms) {
  g_until = millis() + ms;
  g_redraw = true;
}

static void drawSteps() {
  char big[24], small[32];
  if (g_count == 0) {
    face.message("Card Coding", "insert action cards");
    return;
  }
  snprintf(big, sizeof big, "%u %s", (unsigned)g_count, cardprog::stepName(g_steps[g_count - 1]));
  snprintf(small, sizeof small, "%u step%s - touch to run", (unsigned)g_count, g_count == 1 ? "" : "s");
  face.message(big, small);
}

void start() {
  Serial.printf("[Cards] Card Coding on (%u steps)\n", (unsigned)g_count);
  g_mode = CODING;
  // A press or button already held when Card Coding opens (the menu's select) doesn't count
  g_prevTouch = g_ignorePress = sensors.state().touch[0];
  g_prevA = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  g_prevB = remote.button(REMOTE_BTN_B);
  g_leave = false;
  g_redraw = false;
  g_ran = false;
  g_stopCard = false;
  lights.off();
  drawSteps();
  sound.playEffect(sfx::LEVELUP);
}

void end() {
  if (g_mode == CODING) Serial.println("[Cards] Card Coding off (steps kept)");
  g_mode = OFF;
  g_ran = false;
  g_redraw = false;
}

static void run();

static void stop() {
  Serial.println("[Cards] program stopped");
  app::stopProgram();
  g_ran = false;
  lights.off();
  face.message("Stopped", "touch to run again");
  sound.playEffect(sfx::BEEP);
  later(2000);
}

void onCard(int8_t ev) {
  if (g_mode != CODING) return;
  if (ev == cards::CARD_STOP) {
    g_stopCard = true;
    stop();
    return;
  }
  if (app::running() || g_stopCard) return;
  if (ev == cards::CARD_GO) {                       // GO (code 1, printed START before): run the steps
    run();
    return;
  }
  if (ev == cards::CARD_OOPS) {
    if (g_count > 0) {
      --g_count;
      Serial.printf("[Cards] Oops card: %u steps left\n", (unsigned)g_count);
      sound.playEffect(sfx::BEEP);
    }
    g_redraw = false;
    drawSteps();
  } else if (ev == cards::CARD_CLEAR) {
    Serial.println("[Cards] Clear card: steps cleared");
    g_count = 0;
    face.message("Cleared", "insert action cards");
    sound.playEffect(sfx::SAD);
    later(1500);
  } else if (ev >= cards::CARD_FORWARD && ev <= cards::CARD_HAPPY) {
    if (g_count >= CARD_MAX_STEPS) {
      face.message("Full!", "20 steps max");
      sound.playEffect(sfx::ERROR);
      later(1500);
      return;
    }
    g_steps[g_count++] = (uint8_t)ev;
    Serial.printf("[Cards] step %u: %s\n", (unsigned)g_count, cardprog::stepName((uint8_t)ev));
    g_redraw = false;
    drawSteps();
    sound.playEffect(sfx::BEEP);
  } else {  // bad read or a card this firmware doesn't know
    face.message("Try again", ev == cards::INVALID ? "card not read" : "unknown card");
    sound.playEffect(sfx::ERROR);
    later(1500);
  }
}

static void run() {
  if (g_count == 0) {
    face.message("No steps yet", "insert action cards");
    sound.playEffect(sfx::ERROR);
    later(1500);
    return;
  }
  const size_t n = cardprog::build(g_steps, g_count, g_image, sizeof g_image, CARD_DRIVE_SPEED, CARD_DRIVE_SECS);
  elx::LoadError err = elx::LoadError::OK;
  if (n == 0 || !app::runImage(g_image, n, true, &err)) {
    Serial.printf("[Cards] program did not load (%u bytes, error %d)\n", (unsigned)n, (int)err);
    face.message("Oops", "can't run that");
    sound.playEffect(sfx::ERROR);
    later(1500);
    return;
  }
  Serial.printf("[Cards] running %u steps (%u bytes)\n", (unsigned)g_count, (unsigned)n);
  g_ran = true;
  g_redraw = false;
}

void tick(uint32_t dtMs) {
  (void)dtMs;
  const uint32_t now = millis();
  if (g_mode != CODING) return;

  // Head pad, remote A or stick press: run / stop (a fresh press each time)
  const bool touch = sensors.state().touch[0];
  if (!touch) g_ignorePress = false;
  const bool a = remote.button(REMOTE_BTN_A) || remote.button(REMOTE_BTN_STICK);
  const bool b = remote.button(REMOTE_BTN_B);
  const bool runPress = !g_stopCard && ((touch && !g_prevTouch && !g_ignorePress) || (a && !g_prevA && !b));
  const bool backPress = b && !g_prevB && !a;
  g_stopCard = false;
  g_prevTouch = touch;
  g_prevA = a;
  g_prevB = b;

  if (backPress) {  // remote B: back to the menu, steps kept
    if (app::running()) app::stopProgram();
    motion.stop();
    lights.off();
    g_ran = false;
    g_leave = true;
    return;
  }
  if (runPress) {
    if (app::running()) {
      stop();
    } else {
      run();
    }
  }

  // Program finished (or a safety stop ended it)
  if (g_ran && !app::running()) {
    g_ran = false;
    motion.stop();
    lights.off();
    if (!app::stoppedBySafety()) {  // a safety stop keeps its own message
      face.message("Done!", "touch to run again");
      sound.playEffect(sfx::HAPPY);
    }
    later(2000);
  }

  if (g_redraw && !app::running() && (int32_t)(now - g_until) >= 0) {
    g_redraw = false;
    drawSteps();
  }
}

}  // namespace cardcode
