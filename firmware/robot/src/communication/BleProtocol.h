#ifndef BLE_PROTOCOL_H
#define BLE_PROTOCOL_H

#include <ArduinoJson.h>
#include <WString.h>

// Legacy BLE messages that remain until P3 (pairing and device info). Everything else the app
// sends uses the product protocol (ProductProtocol.h, contracts/product/).
class BleProtocol
{
public:
    static String serializeDeviceInfo(const char *msgId, const char *macAddress, const char *deviceName, const char *firmwareVersion, bool bleConnected, bool remoteConnected, bool oledPresent = true, bool mpuPresent = true, const char *remoteMac = nullptr, bool remotePaired = false);
};

#endif // BLE_PROTOCOL_H
