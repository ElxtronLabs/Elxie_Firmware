#include "BleManager.h"
#include "../blocks/blocks.h"
#include <cstring>

#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_CHAR_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_CHAR_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

void BleManager::begin(const char *deviceName)
{
    BLEDevice::init(deviceName);
    BLEDevice::setMTU(247);
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(this);

    BLEService *pService = pServer->createService(NUS_SERVICE_UUID);

    pTxCharacteristic = pService->createCharacteristic(
        NUS_CHAR_TX_UUID,
        BLECharacteristic::PROPERTY_NOTIFY);
    pTxCharacteristic->addDescriptor(new BLE2902());

    pRxCharacteristic = pService->createCharacteristic(
        NUS_CHAR_RX_UUID,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    pRxCharacteristic->setCallbacks(this);

    pService->start();

    // Elxie Blocks VM service on the same connection (src/blocks/ble_transport.cpp)
    blocks::attachBle(pServer);

    BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(NUS_SERVICE_UUID);
    pAdvertising->setScanResponse(true);
    blocks::configureAdvertising(pAdvertising, deviceName);
    pAdvertising->setMinPreferred(0x06);
    pAdvertising->setMinPreferred(0x12);
    BLEDevice::startAdvertising();

    Serial.println("[BLE] Nordic UART Service started & advertising (MTU 247 requested)");
}

void BleManager::onConnect(BLEServer *server)
{
    deviceConnected = true;
    clientReady = false;
    portENTER_CRITICAL(&rxMux);
    rxLineLength = pendingLineLength = 0;
    discardRxLine = false;
    portEXIT_CRITICAL(&rxMux);
    Serial.println("BLE Client connected.");
}

void BleManager::onDisconnect(BLEServer *server)
{
    deviceConnected = false;
    clientReady = false;
    portENTER_CRITICAL(&rxMux);
    rxLineLength = pendingLineLength = 0;
    discardRxLine = false;
    portEXIT_CRITICAL(&rxMux);
    Serial.println("BLE Client disconnected.");
    blocks::onBleDisconnect();
    BLEDevice::startAdvertising();
}

void BleManager::onMtuChanged(BLEServer *server, esp_ble_gatts_cb_param_t *param)
{
    blocks::onBleMtu(param->mtu.mtu);
}

void BleManager::onWrite(BLECharacteristic *characteristic)
{
    const auto value = characteristic->getValue();
    const uint32_t now = millis();
    portENTER_CRITICAL(&rxMux);
    for (size_t i = 0; i < value.length(); i++)
    {
        char ch = value[i];
        if (ch == '\n' || ch == '\r')
        {
            if (!discardRxLine && rxLineLength > 0)
            {
                memcpy(pendingLine, rxLineBuffer, rxLineLength);
                pendingLineLength = rxLineLength;
                pendingLineReceivedAtMs = rxLineStartedAtMs;
            }
            rxLineLength = 0;
            discardRxLine = false;
        }
        else if (!discardRxLine)
        {
            if (rxLineLength == kMaxRxLine || ch == '\0')
                discardRxLine = true;
            else
            {
                if (rxLineLength == 0)
                    rxLineStartedAtMs = now;
                rxLineBuffer[rxLineLength++] = ch;
            }
        }
    }
    portEXIT_CRITICAL(&rxMux);
}

void BleManager::update()
{
    // Periodic tasks / health checks can be added here if needed
}

bool BleManager::getPendingCommand(RobotCommand &cmdOut, InputEvent &eventOut, JsonDocument &rawDocOut)
{
    char lineToProcess[kMaxRxLine + 1];
    portENTER_CRITICAL(&rxMux);
    const size_t length = pendingLineLength;
    if (length == 0)
    {
        portEXIT_CRITICAL(&rxMux);
        return false;
    }
    memcpy(lineToProcess, pendingLine, length);
    const uint32_t receivedAtMs = pendingLineReceivedAtMs;
    pendingLineLength = 0;
    portEXIT_CRITICAL(&rxMux);
    lineToProcess[length] = '\0';

    const bool parsed = BleProtocol::parseIncomingLine(lineToProcess, cmdOut, eventOut, rawDocOut);
    if (parsed)
    {
        cmdOut.receivedAtMs = receivedAtMs;
        cmdOut.hasReceivedAt = true;
        eventOut.receivedAtMs = receivedAtMs;
        eventOut.hasReceivedAt = true;
    }
    return parsed;
}

void BleManager::sendTx(const String &data)
{
    if (!deviceConnected || pTxCharacteristic == nullptr)
        return;

    String payload = data;
    if (!payload.endsWith("\n"))
    {
        payload += "\n";
    }

    const size_t CHUNK_SIZE = 150;
    const uint32_t CHUNK_DELAY_MS = 15;

    for (size_t offset = 0; offset < payload.length(); offset += CHUNK_SIZE)
    {
        size_t length = min(CHUNK_SIZE, payload.length() - offset);
        pTxCharacteristic->setValue((uint8_t *)(payload.c_str() + offset), length);
        pTxCharacteristic->notify();
        delay(CHUNK_DELAY_MS);
    }

    Serial.print("[BLE TX Sent]: ");
    Serial.print(payload);
}
