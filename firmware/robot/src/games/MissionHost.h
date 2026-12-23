#ifndef MISSION_HOST_H
#define MISSION_HOST_H

#include <Arduino.h>
#include "missions/MissionRunner.h"
#include "../hardware/DisplayController.h"
#include "../hardware/LedController.h"
#include "../hardware/BuzzerController.h"

// Robot side of the mission engine: shows ELXIE's reactions (face, lights, sound) for what the
// runner asks for. It decides nothing about stars or motion: the runner and the store do, and the
// RobotController applies the stop and drive permissions (everything still goes through the
// motion gate).
class MissionHost
{
public:
    // Without ports (no profile/storage code in this build) missions are not available.
    void begin(DisplayController *display, LedController *leds, BuzzerController *buzzer,
               mission::ProfilePort *profile, mission::ProgressPort *progress);
    bool available() const { return profile_ && progress_ && profile_->active().valid; }
    // Best stars of the active child (menu locks and stars). False: no child or unreadable.
    bool progress(uint8_t (&best)[mission::MISSION_COUNT]) const;
    mission::ProfilePort *profilePort() const { return profile_; }
    mission::ProgressPort *progressPort() const { return progress_; }

    // Begin an attempt for the active child. False: not started (no child, locked, unknown, busy).
    bool start(mission::MissionId id);
    // Every loop pass while active.
    mission::StepResult update(const mission::Observation &obs);
    void cancel();
    // Every loop pass: a result that was already submitted when the mission was left still has to be saved.
    void service();

    bool active() const { return active_; }
    bool savePending() const { return runner_.phase() == mission::Phase::EVALUATING; }
    bool manualDriveAllowed() const { return active_ && last_.manualDriveAllowed; }
    bool finished() const { return active_ && done_ && static_cast<int32_t>(millis() - endScreenUntil_) >= 0; } // end screen shown

private:
    void present(const mission::StepResult &r);
    void driveLight(uint32_t now); // 1.3/1.4 strip flashing
    void say(const char *big, const char *small, uint32_t ms);
    void light(uint8_t r, uint8_t g, uint8_t b); // steady colour until the next change

    DisplayController *display_ = nullptr;
    LedController *leds_ = nullptr;
    BuzzerController *buzzer_ = nullptr;
    mission::ProfilePort *profile_ = nullptr;
    mission::ProgressPort *progress_ = nullptr;
    mission::MissionRunner runner_;

    bool active_ = false;
    mission::MissionId id_ = mission::MissionId::NONE;
    bool done_ = false;
    mission::StepResult last_;
    uint8_t seen_ = 0;
    uint32_t screenUntil_ = 0;   // a reaction is on the screen until then
    uint32_t endScreenUntil_ = 0;
    uint32_t ledOffAt_ = 0;
    bool happyLights_ = false;         // 1.4: the Happy lights play instead of the travel cue
    uint32_t happySince_ = 0;
    uint8_t lightCue_ = 0xFF;          // 1.3/1.4: last DRIVE_LIGHT arg (0xFF = none yet)
    uint32_t lightShown_ = 0xFFFFFFFF; // 1.3/1.4: colour last sent to the strip, to send changes only
};

#endif // MISSION_HOST_H
