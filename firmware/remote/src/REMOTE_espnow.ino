/* ============================================================
 *  ELXIE HAND REMOTE — ESP-NOW CONTROLLER  (ESP8266 / D1 Mini)
 * ============================================================
 *  Reads the joystick (through a 4051 mux) and 3 buttons and streams them to the paired
 *  robot over ESP-NOW ~50 times a second. Buzzes when the robot reports an obstacle
 *  (short) or a drop (heartbeat), and on local button presses.
 *
 *  Never paired: sends nothing, and any button press gives two long buzzes.
 *  PAIRING: hold the FRONT + BOTTOM buttons while switching the remote on. It buzzes twice,
 *  then looks for a robot in pairing mode for 30 s (robot: "pair" over USB, or hold its touch
 *  pad while switching on). Success = heartbeat buzz, nothing found = one long buzz.
 *
 *  Modules (each .h says what it does):
 *    remote_config.h   every setting: pins, stick orientation, battery, packets
 *    inputs            joystick + buttons (mux, centre, STICK_ROTATED)
 *    radio             ESP-NOW: pairing, joystick packets, battery + info, robot alerts
 *    battery           cell voltage and percent
 *    haptic            vibration patterns
 *    debug             USB commands: info?  stick?  battery?
 *
 *  ESP8266 and ESP32 use DIFFERENT esp-now APIs. This is the ESP8266 side (espnow.h).
 * ============================================================ */

#include <Arduino.h>
#include <EEPROM.h>  // pairing memory (listed here so PlatformIO finds the library)

#include "battery.h"
#include "debug.h"
#include "haptic.h"
#include "inputs.h"
#include "radio.h"
#include "remote_config.h"

static inputs::Raw g_prev = {0, 0, false, false, false};
static unsigned long g_lastSend = 0, g_lastBatt = 0, g_lastInfo = 0;

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- ELXIE ESP-NOW REMOTE STARTING ---");
  debug::banner();

  haptic::begin();
  inputs::begin();  // measures the stick centre: keep the stick untouched at power-on

  // pairing: FRONT + BOTTOM held at power-on (still held 0.8 s later, so not a bump)
  bool wantPairing = digitalRead(PIN_BTN1) == LOW && digitalRead(PIN_BTN2) == LOW;
  if (wantPairing) {
    delay(800);
    wantPairing = digitalRead(PIN_BTN1) == LOW && digitalRead(PIN_BTN2) == LOW;
  }
  radio::begin(wantPairing);
  if (wantPairing)  // wait until both buttons are released, so they don't count as presses
    while (digitalRead(PIN_BTN1) == LOW || digitalRead(PIN_BTN2) == LOW) delay(10);

  const uint16_t mv = battery::readMv();
  Serial.printf("BATTERY %u mV %u%% (raw %u)\n", mv, battery::percent(mv), battery::lastRaw());

  if (radio::linked()) {
    radio::sendInfo();
    haptic::shortBuzz();  // one short = ready
  } else {
    haptic::notPaired();  // two long = not paired
  }
  haptic::blockUntilDone();
  g_prev = inputs::read();
}

void loop() {
  debug::poll();
  const inputs::Raw r = inputs::read();

  // ---- not paired: nothing is sent; a press only reminds the user ----
  if (!radio::linked()) {
    if ((r.btn1 && !g_prev.btn1) || (r.btn2 && !g_prev.btn2) || (r.sw && !g_prev.sw)) {
      Serial.println("[LOG] not paired: hold FRONT + BOTTOM while switching on to pair");
      haptic::notPaired();
    }
    g_prev = r;
    haptic::update();
    delay(2);
    return;
  }

  // ---- local buzz on press ----
  if (r.btn1 && !g_prev.btn1) {
    Serial.println("[LOG] BTN1 (front) pressed");
    haptic::shortBuzz();
  }
  if (r.btn2 && !g_prev.btn2) {
    Serial.println("[LOG] BTN2 (bottom) pressed");
    haptic::shortBuzz();
  }
  if (r.sw && !g_prev.sw) {
    Serial.println("[LOG] SW (joystick) pressed");
    haptic::sine();
  }
  g_prev = r;

  const unsigned long now = millis();
  if (now - g_lastSend >= SEND_PERIOD_MS) {  // joystick ~50 Hz
    radio::sendCommand(inputs::toStick(r), r);
    g_lastSend = now;
  }
  if (now - g_lastBatt >= BATT_REPORT_MS) {  // battery status (shown in the app)
    g_lastBatt = now;
    const uint16_t mv = battery::readMv();
    radio::sendStatus(mv, battery::percent(mv));
    static unsigned long lastLog = 0;
    if (now - lastLog > 30000) {
      lastLog = now;
      Serial.printf("BATTERY %u mV %u%% (raw %u)\n", mv, battery::percent(mv), battery::lastRaw());
    }
  }
  if (now - g_lastInfo >= INFO_REPORT_MS) {  // firmware + settings (robot prints it)
    g_lastInfo = now;
    radio::sendInfo();
  }

  uint8_t alert;
  if (radio::takeAlert(&alert)) {
    if (alert == ALERT_DROP) haptic::heartbeat();
    else if (alert == ALERT_OBSTACLE) haptic::shortBuzz();
  }

  haptic::update();
  delay(2);
}
