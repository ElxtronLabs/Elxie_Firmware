// Program control, the "My Programs" list on the robot, and safety stops.
#pragma once
#include <stdint.h>

#include "vm/vm.h"

namespace profiles { class MissionStore; }

namespace app {
void configureProfilePrograms(bool protectedSlots, profiles::MissionStore* store);
bool profileProgramsProtected();
// ---- App link with child programs protected (spec/03-protocol.md, v1.1)
// `linked`: the app link is up and the product handshake is done; that grants the link.
// `state`: 0 no child active, 1 ready, 2 switching. Saved programs belong to the active child, so
// every change of child bumps the scope and stops a program the app started.
void setAppSession(bool linked, uint8_t state, uint32_t profileId, uint32_t generation);
bool appSessionGranted();
uint16_t appScope();       // never 0
uint8_t appScopeState();

struct LinkSlot { uint16_t size; char name[17]; };
enum class LinkOp : uint8_t { List, Run, Save, Erase };
enum class LinkOutcome : uint8_t { Ok, Empty, Rejected, Storage, LoadError };
struct LinkReply {
  LinkOutcome outcome;
  elx::LoadError loadError;
  LinkSlot slots[elx::LIMIT_NUM_SLOTS];  // List only
};
// One request to the active child's store at a time; false = busy or no child. The answer arrives
// through linkProgramPoll (once). Run starts the program itself when the child is still the same.
bool linkProgramBegin(LinkOp op, uint8_t slot, const uint8_t* bytes = nullptr, size_t length = 0);
bool linkProgramPoll(LinkReply& reply);
bool linkProgramActive();
// Run an image the link keeps in RAM (the "run now" scratch slot 0xFE).
bool runScratch(const uint8_t* image, size_t length, elx::LoadError* err = nullptr);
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
