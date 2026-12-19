// Program control, the "My Programs" list on the robot, and safety stops.
#pragma once
#include <stdint.h>

#include "vm/vm.h"

namespace profiles { class MissionStore; }

namespace app {
void configureProfilePrograms(bool protectedSlots, profiles::MissionStore* store);
bool profileProgramsProtected();
void pollProfilePrograms(bool allowList);
void begin();
void tick(uint32_t dtMs);  // launcher input + emergency-stop checks (every control tick)

bool runSlot(uint8_t slot, elx::LoadError* err = nullptr);
// Run a program image held in RAM (Card Coding). `img` must stay alive while it runs.
// launchHold: the touch press that started it is not an emergency stop until released.
bool stoppedBySafety();  // the last runImage program was ended by an e-stop / lift stop
bool runImage(const uint8_t* img, size_t len, bool launchHold, elx::LoadError* err = nullptr);
void stopProgram();
bool running();
uint8_t runningSlot();  // 0xFF when idle
elx::VM& vm();

uint8_t autorunSlot();
bool setAutorun(uint8_t slot);  // 0xFF = none
void slotsChanged();            // after upload / delete
void showIdle();                // redraw the idle screen (entering Blocks mode)
uint32_t lastInputMs();          // last touch / remote input in the "My Programs" list
bool takeLeaveRequest();         // remote B pressed in the list (leave Blocks mode)

void startIrCalibration();
bool finishIrCalibration();
bool startMagCalibration();  // robot spins for MAG_CAL_MS, then saves
bool magCalibrating();
}  // namespace app
