#ifndef BLE_PROTOCOL_H
#define BLE_PROTOCOL_H

#include <ArduinoJson.h>
#include <WString.h>
#include "../core/RobotCommand.h"
#include "../core/InputEvent.h"
#include "../core/RobotTypes.h"
#include "../hardware/SensorManager.h"

class BleProtocol
{
public:
    // True if the last app input carried "ka":1, i.e. the app repeats it every ~150 ms while
    // the joystick is held (the drive joystick does; one-off taps don't). Only then
    // the robot treats a quiet app as "joystick released".
    static bool appRepeatsInput();
    static void resetAppRepeats(); // on Bluetooth disconnect
    static bool parseIncomingLine(const String &line, RobotCommand &cmdOut, InputEvent &eventOut, JsonDocument &rawDocOut);
    
    static String serializeDeviceInfo(const char *msgId, const char *macAddress, const char *deviceName, const char *firmwareVersion, bool bleConnected, bool remoteConnected, bool oledPresent = true, bool mpuPresent = true, const char *remoteMac = nullptr, bool remotePaired = false);
    static String serializeState(const char *stateStr, const char *ownerStr, bool bleConnected, bool remoteConnected);
    static String serializeHelloAck(const char *msgId, bool accepted, uint8_t protocolVersion = 1);
    static String serializePong(const char *msgId);
    static String serializeTelemetry(const SensorSnapshot &snapshot, InputSource activeOwner, bool bleConnected, bool remoteConnected);
    static String serializeResponse(const char *command, bool success, const char *message = nullptr);
    static String serializeError(const char *message);
};

#endif // BLE_PROTOCOL_H
