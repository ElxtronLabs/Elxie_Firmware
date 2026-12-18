#include <Arduino.h>
#include "config/BoardConfig.h"
#include "core/RobotTypes.h"
#include "core/RobotState.h"
#include "core/RobotCommand.h"
#include "core/InputEvent.h"
#include "core/RobotController.h"
#include "core/ControllerManager.h"
#include "core/LocalMenu.h"
#include "core/PetMode.h"
#include "core/RemotePairing.h"
#include "games/GameManager.h"

#include "hardware/MotorController.h"
#include "hardware/SensorManager.h"
#include "hardware/LedController.h"
#include "hardware/DisplayController.h"
#include "hardware/BuzzerController.h"
#include "hardware/BatteryManager.h"

#include "communication/BleProtocol.h"
#include "communication/BleManager.h"
#include "communication/EspNowProtocol.h"
#include "communication/EspNowManager.h"

#include "blocks/blocks.h"

// Hardware Abstraction Instances
static MotorController motorController;
static SensorManager sensorManager;
static LedController ledController;
static DisplayController displayController;
static BuzzerController buzzerController;
static BatteryManager batteryManager;

// Core Logic Instances
static RobotController robotController;
static ControllerManager controllerManager;
static LocalMenu localMenu;
static PetMode petMode;
static GameManager gameManager;

// Communication Instances
static BleManager bleManager;
static EspNowManager &espNowManager = EspNowManager::getInstance();

void setup()
{
    Serial.begin(115200);
    pairing::markBootStart(); // touch held at power-on = pair a remote (checked at the end of setup)
    delay(1000);

    Serial.println();
    Serial.println("Starting ELXIE Firmware (Local OLED Menu & Control Arbitration)...");
    // One line that says which firmware this is and how it drives (compare with the remote's).
    Serial.printf("ROBOT fw %s (v%s, built %s %s) leftMotorInvert=%d rightMotorInvert=%d freeRideSpeed=%d%%\n",
                  ROBOT_FW_DATE, FIRMWARE_VERSION, __DATE__, __TIME__, MOTOR_B_INVERT, MOTOR_A_INVERT,
                  (int)(RC_SPEED_SCALE * 100 + 0.5f));

    // Initialize HAL Modules
    motorController.begin();
    sensorManager.begin();
    ledController.begin();
    displayController.begin(sensorManager.isOledPresent());
    buzzerController.begin();
    batteryManager.begin();

    // Initialize Core Logic Modules
    gameManager.begin(&displayController, &ledController, &buzzerController, &bleManager, &motorController);
    localMenu.begin(&displayController, &robotController);
    petMode.begin(&ledController, &buzzerController);
    robotController.begin(&motorController, &ledController, &displayController, &buzzerController, &localMenu, &gameManager);
    controllerManager.begin(&robotController);

    // Elxie Blocks engine (needs the HAL above; adds its BLE service in bleManager.begin)
    blocks::begin(ledController, displayController, robotController);
    // Gyro straight-line hold for Free Ride, app driving and games (MPU set up by now)
    motorController.beginGyro(sensorManager.isMpu6050Present());

    // Initialize Communication Modules
    bleManager.begin(DEVICE_NAME);
    espNowManager.begin(REMOTE_MAC);

    // Remote pairing (Stage 5)
    pairing::begin(displayController, ledController, buzzerController, robotController, bleManager);
    if (pairing::bootTouchHeld())
        pairing::start();
}

void loop()
{
    // Run the input safety watchdog before communication, UI, and game work each loop.
    robotController.safetyUpdate();

    // 1. Update HAL services (in Blocks mode the block engine reads the sensors itself)
    const bool blocksMode = blocks::active();
    if (!blocksMode)
        sensorManager.update();
    batteryManager.service(buzzerController);

    // 2. Update Communication services
    bleManager.update();
    espNowManager.update();
    pairing::pollSerial();
    pairing::update();
    const bool pairingMode = pairing::active();

    // 3. Centralized Controller Ownership arbitration
    bool bleConnected = bleManager.isConnected();
    if (!bleConnected)
        BleProtocol::resetAppRepeats();
    bool espNowConnected = espNowManager.isConnected();
    controllerManager.update(bleConnected, espNowConnected);

    // 4. Petting at home (hold the touch pad), then the home screen: idle eyes (blushing
    //    while petted), or the icon menu once the remote is used; Free Ride screen
    const bool atHome = !blocksMode && !pairingMode && robotController.getState().mode == TopLevelState::IDLE;
    petMode.update(atHome, atHome && sensorManager.getSnapshot().touchActive);
    if (!blocksMode)
    {
        localMenu.update(batteryManager.isLow(), espNowConnected, bleConnected, pairingMode, petMode.blushing());
    }

    // 5. Process incoming BLE messages
    RobotCommand bleCmd;
    InputEvent bleEvent;
    JsonDocument rawDoc;
    if (bleManager.getPendingCommand(bleCmd, bleEvent, rawDoc))
    {
        const char *type = rawDoc["type"];
        const char *name = rawDoc["name"];
        if (type && strcmp(type, "cmd") == 0 && name && strcmp(name, "activity.startFreeRide") == 0)
        {
            const char *id = rawDoc["id"];
            if (id && id[0] && strlen(id) < 64)
            {
                const char *error = nullptr;
                if (!rawDoc["v"].is<int>() || rawDoc["v"].as<int>() != 1)
                    error = "VERSION_MISMATCH";
                else if (!rawDoc["data"].is<JsonObjectConst>() || rawDoc["data"].size() != 0)
                    error = "INVALID_MESSAGE";
                else if (!bleManager.isConnected() || !bleManager.isClientReady())
                    error = "UNAUTHORIZED";
                else if (!controllerManager.isFreshInput(bleCmd.source, bleCmd.receivedAtMs, bleCmd.hasReceivedAt))
                    error = "INVALID_STATE";
                else if (pairingMode || blocksMode || !robotController.startFreeRide())
                    error = "BUSY";

                JsonDocument response;
                response["v"] = 1;
                response["type"] = "res";
                response["id"] = id;
                response["ok"] = error == nullptr;
                if (error)
                {
                    response["error"]["code"] = error;
                    response["error"]["retryable"] = false;
                }
                else
                    response["data"]["state"] = "RC";
                String line;
                serializeJson(response, line);
                bleManager.sendTx(line);
            }
        }
        else if (type && strcmp(type, "pair_remote") == 0)
        {
            const char *msgId = rawDoc["id"] | "";
            pairing::start();
            bleManager.sendTx(String("{\"v\":1,\"type\":\"pair_remote_ack\",\"id\":\"") + msgId +
                              "\",\"payload\":{\"started\":true,\"seconds\":30}}");
        }
        else if (type && strcmp(type, "cancel_pair_remote") == 0)
        {
            pairing::cancel();
        }
        else if (type && strcmp(type, "unpair_remote") == 0)
        {
            pairing::forget();
        }
        else if (type && strcmp(type, "hello") == 0)
        {
            const char *msgId = rawDoc["id"] | "hello-001";
            uint8_t protoVer = rawDoc["payload"]["protocolVersion"] | rawDoc["v"] | 1;
            bool accepted = (protoVer == 1);
            String ackMsg = BleProtocol::serializeHelloAck(msgId, accepted, 1);
            Serial.printf("[Event] Handshake 'hello' received (id: %s). Sending ack (accepted=%s)\n", msgId, accepted ? "true" : "false");
            bleManager.sendTx(ackMsg);
            if (accepted)
            {
                bleManager.setClientReady(true);
            }
        }
        else if (type && strcmp(type, "device_info_request") == 0)
        {
            const char *msgId = rawDoc["id"] | "";
            String macAddress = BLEDevice::getAddress().toString().c_str();
            macAddress.toUpperCase();
            macAddress.replace(":", "");
            String devInfoMsg = BleProtocol::serializeDeviceInfo(
                msgId,
                macAddress.c_str(),
                DEVICE_NAME,
                FIRMWARE_VERSION,
                bleConnected,
                espNowConnected,
                sensorManager.isOledPresent(),
                sensorManager.isMpu6050Present(),
                pairing::remoteMacString().c_str(),
                espNowManager.hasStoredRemote());
            Serial.printf("[Event] 'device_info_request' received (id: %s). Sending device_info response.\n", msgId);
            bleManager.sendTx(devInfoMsg);
        }
        else if (type && strcmp(type, "ping") == 0)
        {
            const char *msgId = rawDoc["id"] | "";
            String pongMsg = BleProtocol::serializePong(msgId);
            bleManager.sendTx(pongMsg);
        }
        else
        {
            const char *command = rawDoc["command"];
            if (command && strcmp(command, "task_start") == 0)
            {
                if (!controllerManager.isFreshInput(bleCmd.source, bleCmd.receivedAtMs, bleCmd.hasReceivedAt))
                {
                    Serial.println("[Event] Reject stale BLE task_start");
                }
                else
                {
                    const char *msgId = rawDoc["id"] | "task-001";
                    uint8_t taskId = rawDoc["payload"]["taskId"] | 1;
                    Serial.printf("[Event] Process BLE task_start: task %d (id: %s)\n", taskId, msgId);
                    gameManager.startTask(taskId, msgId);
                }
            }
            else if (command && strcmp(command, "run_seq") == 0)
            {
                if (!controllerManager.isFreshInput(bleEvent.source, bleEvent.receivedAtMs, bleEvent.hasReceivedAt))
                {
                    Serial.println("[Event] Reject stale BLE run_seq");
                }
                else
                {
                    Serial.println("[Event] Process BLE run_seq command");
                    gameManager.runSequence();
                }
            }
            else if (bleCmd.type == CommandType::START_GAME)
            {
                if (!controllerManager.isFreshInput(bleCmd.source, bleCmd.receivedAtMs, bleCmd.hasReceivedAt))
                {
                    Serial.println("[Event] Reject stale BLE START_GAME");
                }
                else
                {
                    const char *msgId = bleCmd.game.reqId[0] != '\0' ? bleCmd.game.reqId : (rawDoc["id"] | "game-001");
                    snprintf(bleCmd.game.reqId, sizeof(bleCmd.game.reqId), "%s", msgId);
                    const char *gIdStr = rawDoc["payload"]["gameId"] | "color_quest";
                    uint8_t lvl = rawDoc["payload"]["level"] | 1;

                    if (strcmp(gIdStr, "reflex_dash") != 0 && strcmp(gIdStr, "echo_memory") != 0 && strcmp(gIdStr, "driving_pro") != 0)
                    {
                        String resp = BleProtocol::serializeGameStarted(msgId, gIdStr, lvl);
                        bleManager.sendTx(resp);
                    }

                    Serial.printf("[Event] Process BLE START_GAME: %s level %d (id: %s)\n", gIdStr, lvl, msgId);
                    controllerManager.processCommand(bleCmd);
                }
            }
            else if (bleCmd.type == CommandType::ABORT_GAME)
            {
                if (!controllerManager.isFreshInput(bleCmd.source, bleCmd.receivedAtMs, bleCmd.hasReceivedAt))
                {
                    Serial.println("[Event] Reject stale BLE ABORT_GAME");
                }
                else
                {
                    const char *msgId = rawDoc["id"] | "abort-001";
                    String resp = BleProtocol::serializeGameAborted(msgId);
                    bleManager.sendTx(resp);

                    Serial.println("[Event] Process BLE ABORT_GAME");
                    controllerManager.processCommand(bleCmd);
                }
            }
            else
            {
                // The legacy parser also emits STOP_MOTORS for joystick
                // messages. A blocked app joystick must not interrupt the
                // remote. Standalone stop commands still go through normally.
                const bool blockedAppJoystickStop = !blocksMode &&
                    bleEvent.type == InputEventType::JOYSTICK &&
                    bleCmd.type == CommandType::STOP_MOTORS &&
                    controllerManager.getMovementOwner() == InputSource::ESP_NOW;
                if (bleCmd.type != CommandType::NONE && !blockedAppJoystickStop)
                {
                    Serial.printf("[Event] Process BLE Command Type: %d\n", (int)bleCmd.type);
                    controllerManager.processCommand(bleCmd);
                }
                if (bleEvent.type != InputEventType::NONE)
                {
                    Serial.printf("[Event] Process BLE Input Event Type: %d\n", (int)bleEvent.type);
                    controllerManager.processInputEvent(bleEvent);
                }
            }
        }
    }

    // 6. Process incoming ESP-NOW messages
    InputEvent espNowEvent;
    if (espNowManager.getLatestInputEvent(espNowEvent))
    {
        if (!bleConnected && controllerManager.getActiveOwner() == InputSource::ESP_NOW &&
            !blocksMode && !pairingMode &&
            controllerManager.isFreshInput(espNowEvent.source, espNowEvent.receivedAtMs, espNowEvent.hasReceivedAt))
        {
            localMenu.handleInput(espNowEvent);
        }
        controllerManager.processInputEvent(espNowEvent);
    }

    // 7. Update Robot Controller state machine
    if (!pairingMode) // the pairing screen owns the OLED meanwhile
        robotController.update(sensorManager.getSnapshot(), batteryManager.isLow());

    // 7a. Motors: gyro straight-line hold and trim (Blocks mode drives the motors itself)
    if (!blocksMode)
        motorController.update();

    // 7b. Elxie Blocks: Blocks BLE service, and the block engine while in Blocks mode
    blocks::loop();

    // 8. Send live telemetry to mobile if BLE is connected and robot is in RC or GAME mode
    static unsigned long lastTelemetryMs = 0;
    unsigned long now = millis();
    if (now - lastTelemetryMs >= 200)
    {
        lastTelemetryMs = now;
        TopLevelState currentMode = robotController.getState().mode;
        if (bleConnected)
        {
            String telemetryLine = BleProtocol::serializeTelemetry(
                sensorManager.getSnapshot(),
                currentMode,
                controllerManager.getActiveOwner(),
                bleConnected,
                espNowConnected);
            bleManager.sendTx(telemetryLine);
        }
    }
}
