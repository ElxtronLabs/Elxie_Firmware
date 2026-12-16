#include "battery.h"

#include "ElxiePairingProtocol.h"
#include "inputs.h"
#include "remote_config.h"

namespace battery {

static float g_smooth = 0;
static uint16_t g_raw = 0;

uint16_t readMv() {
  inputs::readMux(CH_BATT);  // settle after switching the mux
  long sum = 0;
  for (int i = 0; i < 8; ++i) sum += inputs::readMux(CH_BATT);
  const float vPin = (sum / 8.0f) * A0_FULL_SCALE_V / 1023.0f;
  const float rLow = A0_LOAD > 0 ? BATT_R_BOTTOM * A0_LOAD / (BATT_R_BOTTOM + A0_LOAD) : BATT_R_BOTTOM;
  g_raw = (uint16_t)(sum / 8);
  const float vBat = vPin * (BATT_R_TOP + rLow) / rLow * BATT_CAL;
  const float mv = vBat * 1000.0f;
  g_smooth = g_smooth <= 0 ? mv : g_smooth * 0.7f + mv * 0.3f;
  return (uint16_t)(g_smooth + 0.5f);
}

uint8_t percent(uint16_t mv) { return elxLinearPercent(mv, BATT_FULL_MV, BATT_EMPTY_MV, 0); }
uint16_t lastRaw() { return g_raw; }

}  // namespace battery
