#include "BleProtocol.h"

#include <math.h>

#include <string.h>

String BleProtocol::serializeDeviceInfo(const char *msgId, const char *macAddress, const char *deviceName, const char *firmwareVersion, bool bleConnected, bool remoteConnected, bool oledPresent, bool mpuPresent, const char *remoteMac, bool remotePaired)
{
    JsonDocument doc;
    doc["v"] = 1;
    doc["type"] = "device_info";
    if (msgId && strlen(msgId) > 0)
    {
        doc["id"] = msgId;
    }

    JsonObject payload = doc["payload"].to<JsonObject>();
    payload["deviceId"] = macAddress ? macAddress : "7C4FAD214341";
    payload["name"] = deviceName ? deviceName : "elxie-robot";
    payload["model"] = "ESP32-S3 N16R8";
    payload["firmware"] = firmwareVersion ? firmwareVersion : "1.0.0";
    payload["protocolVersion"] = 1;
    if (remoteMac)
    {
        payload["remoteMac"] = remoteMac;       // Stage 5: the hand remote this robot listens to
        payload["remotePaired"] = remotePaired; // false = BoardConfig default, never paired
    }

    JsonObject caps = payload["capabilities"].to<JsonObject>();
    caps["ble"] = bleConnected;
    caps["espNow"] = remoteConnected;
    caps["oled"] = oledPresent;
    caps["led"] = true;
    caps["sensors"] = mpuPresent;

    String out;
    serializeJson(doc, out);
    return out;
}
