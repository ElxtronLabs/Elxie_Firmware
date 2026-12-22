#ifndef ROBOT_CONTROLLER_H
#define ROBOT_CONTROLLER_H

#include "RobotTypes.h"
#include "RobotState.h"
#include "RobotCommand.h"
#include "InputEvent.h"
#include "../hardware/MotorController.h"
#include "MotionGate.h"
#include "MotorSink.h"
#include "../hardware/LedController.h"
#include "../hardware/DisplayController.h"
#include "../hardware/BuzzerController.h"
#include "../hardware/SensorManager.h"
#include "../games/GameManager.h"
#include "../games/MissionHost.h"
#include "../communication/FreeRideRules.h"

class LocalMenu; // Forward declaration

class RobotController
{
public:
    void begin(MotorController *motors, LedController *leds, DisplayController *display, BuzzerController *buzzer, LocalMenu *menu = nullptr, GameManager *gameManager = nullptr);
    void update(const SensorSnapshot &sensors = SensorSnapshot{}, bool batteryLow = false);

    void onOwnershipChanged(InputSource previousOwner, InputSource newOwner);
    void handleCommand(const RobotCommand &cmd);
    void handleInputEvent(const InputEvent &event);

    const RobotState &getState() const { return currentState; }

    // Missions (games/MissionHost): null or without ports = not available in this build
    void setMissionHost(MissionHost *host) { pMissions = host; }
    bool missionsAvailable() const { return pMissions && pMissions->available(); }
    bool missionProgress(uint8_t (&best)[mission::MISSION_COUNT]) const { return pMissions && pMissions->progress(best); }

    // Elxie Blocks (src/blocks/blocks.cpp)
    void enterBlocks();
    void exitBlocks();
    void beginProfileSwitch();
    void finishProfileSwitch();
    bool profileSwitching() const { return profileSwitching_; }
    void goIdle(); // remote pairing: end RC / games and stop

    // ---- App side of the product protocol (communication/RobotApi.cpp)
    bool appStartFreeRide();                          // idle -> Free Ride started by the app; false if busy
    void appDrive(uint16_t sessionId, uint16_t seq, int16_t x, int16_t y); // -1000..1000, owner must be the app
    void stopMotion();                                // control.stop: immediate, any owner, keeps the session
    uint16_t appSessionId() const { return gate.sessionId(); }
    product::Starter freeRideStarter() const { return rcStarter; }
    // Why motion last stopped by itself (lease, session, head touch); NONE once taken.
    StopReason takeStopEvent() { const StopReason r = stopEvent; stopEvent = StopReason::NONE; return r; }

    // USB checks for the motors ("rcdebug", "yawtest", "drivetest"); false if not one of them
    bool motorSerialCommand(const char *line);

private:
    void transitionToState(TopLevelState newState);
    void stopAllMotion();
    void stopMission(const char* title, const char* detail);
    // Free Ride: ask for wheel speeds from a source, with the collision stop applied
    static void mixDrive(float x, float y, int16_t &left, int16_t &right); // joystick units +-255
    void rcRequest(InputSource source, int16_t left, int16_t right);
    void rcObstacleUpdate(const SensorSnapshot &sensors, uint8_t stopCm = 0, uint8_t clearCm = 0);
    void missionUpdate(const SensorSnapshot &sensors);

    MotorController *pMotors = nullptr;
    LedController *pLeds = nullptr;
    DisplayController *pDisplay = nullptr;
    BuzzerController *pBuzzer = nullptr;
    LocalMenu *pLocalMenu = nullptr;
    GameManager *pGameManager = nullptr;
    MissionHost *pMissions = nullptr;

    RobotState currentState;

    // Free Ride collision stop (front ultrasonic sensor)
    int16_t rcReqLeft = 0, rcReqRight = 0; // what the joystick asks for
    uint8_t rcCloseCount = 0;              // consecutive readings at or below RC_OBSTACLE_STOP_CM
    uint8_t rcClearCount = 0;              // consecutive clear readings (needed to lift the stop)
    bool rcBlocked = false;                // forward driving is blocked
    unsigned long rcBackoffUntil = 0;      // automatic back-off running until this time (0 = none)
    bool rcWaitRelease = false;            // after the back-off: stand still until the stick is let go
    bool rcNeedRelease = false;            // after a stop: forward must be let go of before it is allowed again

    product::Starter rcStarter = product::Starter::NONE; // who started the running Free Ride
    StopReason stopEvent = StopReason::NONE;
    bool touchWas = false;
    bool profileSwitching_ = false;

    // The one path to the wheels for manual driving (see MotionGate.h)
    MotorSink motorSink;
    MotionGate gate;

};

#endif // ROBOT_CONTROLLER_H
