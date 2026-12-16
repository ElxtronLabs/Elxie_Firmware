#include "radio.h"

#include <ESP8266WiFi.h>
#include <espnow.h>
#include <string.h>

#include "ElxiePairing.h"
#include "haptic.h"
#include "remote_config.h"

namespace radio {

static uint8_t g_robot[6] = DEFAULT_ROBOT_MAC;
static bool g_linked = false;
static volatile uint8_t g_alert = ALERT_OK;
static volatile bool g_alertFlag = false;

static void onRecv(uint8_t* mac, uint8_t* data, uint8_t len) {
  if (elxpair::onRecv(mac, data, len)) return;  // pairing packet
  if (len != sizeof(FeedbackPacket)) return;
  FeedbackPacket fb;
  memcpy(&fb, data, sizeof(fb));
  g_alert = fb.alert;
  g_alertFlag = true;
}

static bool pairNow() {
  Serial.println("PAIRING: looking for a robot in pairing mode (30 s)");
  haptic::shortBuzz();
  haptic::blockUntilDone();
  delay(150);
  haptic::shortBuzz();
  haptic::blockUntilDone();
  uint8_t robot[6];
  const bool ok = elxpair::run(30000, robot, []() {
    static unsigned long last = 0;  // a tiny tick every second while searching
    if (millis() - last > 1000) {
      last = millis();
      haptic::shortBuzz();
    }
    haptic::update();
  });
  haptic::stop();
  if (ok) {
    memcpy(g_robot, robot, 6);
    char macStr[18];
    elxpair::macToString(g_robot, macStr);
    Serial.printf("PAIRED with robot %s\n", macStr);
    delay(300);
    haptic::heartbeat();
  } else {
    Serial.println("PAIRING: no robot found, keeping the old one");
    digitalWrite(PIN_MOTOR, HIGH);
    delay(1000);
    digitalWrite(PIN_MOTOR, LOW);
  }
  haptic::blockUntilDone();
  return ok;
}

bool begin(bool wantPairing) {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != 0) {
    Serial.println("[RADIO] ESP-NOW failed to start");
    while (1) {  // fatal: buzz forever
      digitalWrite(PIN_MOTOR, HIGH);
      delay(100);
      digitalWrite(PIN_MOTOR, LOW);
      delay(400);
    }
  }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);  // send + receive
  esp_now_register_recv_cb(onRecv);

  bool paired = elxpair::loadRobotMac(g_robot);
  char macStr[18];
  elxpair::macToString(g_robot, macStr);
  if (paired) Serial.printf("[RADIO] robot %s (paired)\n", macStr);
  else if (REQUIRE_PAIRING) Serial.println("[RADIO] robot: none (not paired: hold FRONT + BOTTOM while switching on to pair)");
  else Serial.printf("[RADIO] robot %s (default)\n", macStr);

  if (wantPairing && pairNow()) paired = true;
  g_linked = paired || !REQUIRE_PAIRING;
  if (g_linked) esp_now_add_peer(g_robot, ESP_NOW_ROLE_COMBO, 1, NULL, 0);
  return g_linked;
}

bool linked() { return g_linked; }
const uint8_t* robotMac() { return g_robot; }

void sendCommand(const inputs::Stick& s, const inputs::Raw& r) {
  CommandPacket pkt;
  pkt.x = s.x;
  pkt.y = s.y;
  pkt.btn1 = r.btn1 ? 1 : 0;
  pkt.btn2 = r.btn2 ? 1 : 0;
  pkt.sw = r.sw ? 1 : 0;
  esp_now_send(g_robot, (uint8_t*)&pkt, sizeof(pkt));
}

void sendStatus(uint16_t battMv, uint8_t battPct) {
  ElxRemoteStatus st;
  memcpy(st.magic, "ELXS", 4);
  st.version = ELX_PAIR_VERSION;
  st.battMv = battMv;
  st.battPct = battPct;
  esp_now_send(g_robot, (uint8_t*)&st, sizeof st);
}

void sendInfo() {
  ElxRemoteInfo info;
  memset(&info, 0, sizeof info);
  memcpy(info.magic, "ELXI", 4);
  info.version = ELX_PAIR_VERSION;
  strncpy(info.fw, REMOTE_FW_VERSION, sizeof info.fw);
  info.stickRotated = STICK_ROTATED;
  info.centreX4 = (uint8_t)(inputs::centreX() / 4);
  info.centreY4 = (uint8_t)(inputs::centreY() / 4);
  esp_now_send(g_robot, (uint8_t*)&info, sizeof info);
}

bool takeAlert(uint8_t* alert) {
  static uint8_t prev = ALERT_OK;
  if (!g_alertFlag) return false;
  g_alertFlag = false;
  if (g_alert == prev) return false;  // only on change
  prev = g_alert;
  *alert = prev;
  return true;
}

}  // namespace radio
