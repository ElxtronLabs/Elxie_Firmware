#include "BleProtocol.h"

#include <math.h>

#include "../hardware/BatteryLevel.h"
#include "../core/PetMode.h"
#include "EspNowManager.h"
#include <string.h>

static bool g_appRepeats = false;
bool BleProtocol::appRepeatsInput() { return g_appRepeats; }
void BleProtocol::resetAppRepeats() { g_appRepeats = false; }

bool BleProtocol::parseIncomingLine(const String &line, RobotCommand &cmdOut, InputEvent &eventOut, JsonDocument &rawDocOut)
{
    cmdOut = RobotCommand();
    eventOut = InputEvent();

    DeserializationError error = deserializeJson(rawDocOut, line);
    if (error)
        return false;

    cmdOut.source = InputSource::BLE;
    eventOut.source = InputSource::BLE;

    const char *type = rawDocOut["type"];
    const char *command = rawDocOut["command"];

    // 1. Direct motion/hardware commands from legacy file 1 contract
    if (type && strcmp(type, "move") == 0)
    {
        cmdOut.type = CommandType::DRIVE_DIRECT;
        const char *dir = rawDocOut["direction"] | "stop";
        int speed = rawDocOut["speed"] | 180;
        if (strcmp(dir, "forward") == 0 || strcmp(dir, "front") == 0)
        {
            cmdOut.drive.leftSpeed = speed;
            cmdOut.drive.rightSpeed = speed;
        }
        else if (strcmp(dir, "backward") == 0 || strcmp(dir, "back") == 0)
        {
            cmdOut.drive.leftSpeed = -speed;
            cmdOut.drive.rightSpeed = -speed;
        }
        else if (strcmp(dir, "left") == 0)
        {
            cmdOut.drive.leftSpeed = 0;
            cmdOut.drive.rightSpeed = speed;
        }
        else if (strcmp(dir, "right") == 0)
        {
            cmdOut.drive.leftSpeed = speed;
            cmdOut.drive.rightSpeed = 0;
        }
        else
        {
            cmdOut.type = CommandType::STOP_MOTORS;
        }
        return true;
    }

    if (type && strcmp(type, "stop") == 0)
    {
        cmdOut.type = CommandType::STOP_MOTORS;
        return true;
    }

    // 2. Structured JSON SSoT Command Messages
    if (type && strcmp(type, "command") == 0 && command)
    {

        if (strcmp(command, "led_set") == 0)
        {
            cmdOut.type = CommandType::SET_LED_COLOR;
            cmdOut.led.r = rawDocOut["r"] | 0;
            cmdOut.led.g = rawDocOut["g"] | 0;
            cmdOut.led.b = rawDocOut["b"] | 0;
            return true;
        }

        if (strcmp(command, "honk") == 0)
        {
            cmdOut.type = CommandType::PLAY_BUZZER_TONE;
            cmdOut.buzzer.frequency = rawDocOut["frequency"] | 2000;
            cmdOut.buzzer.durationMs = rawDocOut["duration"] | 200;
            eventOut.type = InputEventType::HONK;
            return true;
        }
    }

    // 3. Mobile input format:
    // {"v":1,"type":"input","ts":1790797156355,"payload":{"inputType":"joystick","dir":"up","magnitude":0.96}}
    if (type && strcmp(type, "input") == 0)
    {
        JsonObject payload = rawDocOut["payload"];
        if (!payload.isNull())
        {
            g_appRepeats = (int)(payload["ka"] | 0) == 1; // this message will be repeated while held
            const char *dir = payload["dir"] | payload["action"] | "";
            if (strcmp(dir, "pet") == 0)
            {
                eventOut.type = InputEventType::PET;
                return true;
            }
            if (strcmp(dir, "honk") == 0)
            {
                eventOut.type = InputEventType::HONK;
                return true;
            }

            const char *inputType = payload["inputType"] | "";
            if (strcmp(inputType, "joystick") == 0 || strlen(dir) > 0)
            {
                eventOut.type = InputEventType::JOYSTICK;
                float mag = payload["magnitude"] | 1.0f;
                mag = constrain(mag, 0.0f, 1.0f);
                int16_t speed = (int16_t)(mag * 255.0f);

                if (strcmp(dir, "up") == 0 || strcmp(dir, "forward") == 0)
                {
                    eventOut.data.joystick.x = 0;
                    eventOut.data.joystick.y = speed;
                }
                else if (strcmp(dir, "down") == 0 || strcmp(dir, "backward") == 0)
                {
                    eventOut.data.joystick.x = 0;
                    eventOut.data.joystick.y = -speed;
                }
                else if (strcmp(dir, "left") == 0)
                {
                    eventOut.data.joystick.x = -speed;
                    eventOut.data.joystick.y = 0;
                }
                else if (strcmp(dir, "right") == 0)
                {
                    eventOut.data.joystick.x = speed;
                    eventOut.data.joystick.y = 0;
                }
                else
                {
                    eventOut.data.joystick.x = 0;
                    eventOut.data.joystick.y = 0;
                    cmdOut.type = CommandType::STOP_MOTORS;
                }

                if (!payload["x"].isNull() && !payload["y"].isNull())
                {
                    float rawX = payload["x"].as<float>();
                    float rawY = payload["y"].as<float>();
                    if (fabs(rawX) <= 1.0f && fabs(rawY) <= 1.0f && (rawX != 0.0f || rawY != 0.0f))
                    {
                        eventOut.data.joystick.x = (int16_t)constrain(round(rawX * 255.0f), -255.0f, 255.0f);
                        eventOut.data.joystick.y = (int16_t)constrain(round(rawY * 255.0f), -255.0f, 255.0f);
                    }
                    else
                    {
                        eventOut.data.joystick.x = (int16_t)constrain(round(rawX), -255.0f, 255.0f);
                        eventOut.data.joystick.y = (int16_t)constrain(round(rawY), -255.0f, 255.0f);
                    }
                }

                return true;
            }
        }
    }

    return true; // Valid JSON parsed even if command is unmapped/informational
}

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

String BleProtocol::serializeState(const char *stateStr, const char *ownerStr, bool bleConnected, bool remoteConnected)
{
    JsonDocument doc;
    doc["type"] = "state";
    doc["state"] = stateStr;
    doc["controlOwner"] = ownerStr;
    doc["bleConnected"] = bleConnected;
    doc["remoteConnected"] = remoteConnected;
    String out;
    serializeJson(doc, out);
    return out;
}

String BleProtocol::serializeHelloAck(const char *msgId, bool accepted, uint8_t protocolVersion)
{
    JsonDocument doc;
    doc["v"] = 1;
    doc["type"] = "hello_ack";
    if (msgId && strlen(msgId) > 0)
        doc["id"] = msgId;
    else
        doc["id"] = "hello-ack";

    JsonObject payload = doc["payload"].to<JsonObject>();
    payload["device"] = "elxie-robot";
    payload["protocolVersion"] = protocolVersion;
    payload["accepted"] = accepted;

    String out;
    serializeJson(doc, out);
    return out;
}

String BleProtocol::serializePong(const char *msgId)
{
    JsonDocument doc;
    doc["v"] = 1;
    doc["type"] = "pong";
    if (msgId && strlen(msgId) > 0)
        doc["id"] = msgId;
    String out;
    serializeJson(doc, out);
    return out;
}

String BleProtocol::serializeTelemetry(const SensorSnapshot &snapshot, InputSource activeOwner, bool bleConnected, bool remoteConnected)
{
    JsonDocument doc;
    doc["v"] = 1;
    doc["type"] = "telemetry";
    doc["timestamp"] = snapshot.timestamp > 0 ? snapshot.timestamp : millis();
    doc["direction"] = snapshot.heading;

    JsonObject dist = doc["distance"].to<JsonObject>();
    dist["front"] = snapshot.frontDistanceCm;

    JsonObject obs = doc["obstacle"].to<JsonObject>();
    obs["frontLeft"] = snapshot.obstacleFrontLeft;
    obs["frontRight"] = snapshot.obstacleFrontRight;

    JsonObject motion = doc["motion"].to<JsonObject>();
    motion["sudden"] = snapshot.suddenMotion;

    // robot: % and volts of the 2-cell pack; remote: % and volts of its cell, only while
    // the paired remote is reporting (left out otherwise).
    JsonObject batt = doc["battery"].to<JsonObject>();
    batt["robot"] = battery::percent();
    batt["robotV"] = roundf(battery::packMv() / 10.0f) / 100.0f;
    uint8_t remotePct;
    uint16_t remoteMv;
    if (EspNowManager::getInstance().remoteBattery(remotePct, remoteMv))
    {
        batt["remote"] = remotePct;
        batt["remoteV"] = roundf(remoteMv / 10.0f) / 100.0f;
    }

    JsonObject touch = doc["touch"].to<JsonObject>();
    touch["event"] = snapshot.touchActive ? "touched" : "none";

    // Petting at home (touch pad held > 0.5 s, robot idle): for the app's trust level.
    JsonObject petObj = doc["pet"].to<JsonObject>();
    petObj["active"] = pet::active();
    petObj["seconds"] = pet::seconds();

    JsonObject ctrl = doc["controller"].to<JsonObject>();
    if (activeOwner == InputSource::BLE)
        ctrl["active"] = "mobile";
    else if (activeOwner == InputSource::ESP_NOW)
        ctrl["active"] = "remote";
    else
        ctrl["active"] = "none";

    ctrl["bleConnected"] = bleConnected;
    ctrl["remoteConnected"] = remoteConnected;

    String out;
    serializeJson(doc, out);
    return out;
}

String BleProtocol::serializeResponse(const char *command, bool success, const char *message)
{
    JsonDocument doc;
    doc["type"] = "response";
    doc["command"] = command;
    doc["success"] = success;
    if (message)
        doc["message"] = message;
    String out;
    serializeJson(doc, out);
    return out;
}

String BleProtocol::serializeError(const char *message)
{
    JsonDocument doc;
    doc["type"] = "error";
    doc["message"] = message;
    String out;
    serializeJson(doc, out);
    return out;
}
