// Elxie Blocks inside the Home firmware: glue between the game firmware and the
// block engine (VM, sensors, motion, face, sound, lights, Blocks BLE service).
//
// Blocks mode starts when the app's Blocks page talks to the robot (any frame on
// the Blocks BLE service). RobotController then sits in TopLevelState::BLOCKS and
// the block engine owns motors, OLED, LEDs and buzzer. Starting RC or a game from
// the app ends Blocks mode, and so does the app leaving once no program runs.
#pragma once

namespace mission {
class ProfilePort;
class ProgressPort;
}
#include <stdint.h>

#include "../games/missions/RuleMissionView.h"

class BLEServer;
class BLEAdvertising;
class LedController;
class DisplayController;
class RobotController;

namespace blocks {
// After the hardware controllers are begun and before BleManager::begin().
void begin(LedController& leds, DisplayController& display, RobotController& robot);
// Called by BleManager.
void attachBle(BLEServer* server);
void configureAdvertising(BLEAdvertising* adv, const char* name);
void onBleMtu(uint16_t mtu);
void onBleDisconnect();
// Every Arduino loop().
void loop();
void pollCards();
bool cardScanReady();
void setProfileCardHandler(bool (*handler)(int8_t));
bool active();      // true while the block engine owns the robot
void deactivate();  // leave Blocks mode now (e.g. remote pairing starts)
void openPrograms();   // "Block Coding" in the robot's menu: the saved programs list
void openCardCoding(); // "Card Coding" in the robot's menu
// Adventure 2 (Card Magic): from the Games menu. missionId = mission::MissionId (5..10 = 2.1..2.6).
void openCardMagic(uint8_t missionId);
// The mission engine's ports for Card Magic and Bat Ears (same as the MissionHost's; null = unavailable).
void setMissionPorts(mission::ProfilePort* profile, mission::ProgressPort* progress);
bool missionSavePending();  // an adventure result is still being saved (profile switches wait)
// Adventure 3 (Bat Ears): from the Games menu. missionId = mission::MissionId (11..15 = 3.1..3.5).
void openBatEars(uint8_t missionId);
// Missions 3.3-3.5 in the app: see bat_ears.h.
void setMissionAppLink(bool up);
bool missionState(mission::RuleMissionView& out);
bool takeMissionState(mission::RuleMissionView& out);
bool missionJoin(uint32_t attempt);
bool missionRule(uint32_t attempt, uint8_t action);
bool missionInput(uint32_t attempt, mission::RuleInput input);
// Adventure 4 (Road Runner): from the Games menu. missionId = mission::MissionId (16..22 = 4.1..4.7).
void openRoadRunner(uint8_t missionId);
// USB serial factory commands (calmag, compass?, tilttest, tilt). Returns false if the
// line is not one of them. See docs/BLOCKS_README.md.
bool serialCommand(const char* line);
}  // namespace blocks
