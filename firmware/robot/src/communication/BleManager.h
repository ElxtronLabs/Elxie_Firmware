#ifndef BLE_MANAGER_H
#define BLE_MANAGER_H

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <WString.h>

#include "../config/BoardConfig.h"
#include "../core/RobotCommand.h"
#include "../core/InputEvent.h"
#include "BleProtocol.h"
#include "FrameQueue.h"

class BleManager : public BLEServerCallbacks, public BLECharacteristicCallbacks
{
public:
    void begin(const char *deviceName = DEVICE_NAME);
    void update();

    bool isConnected() const { return deviceConnected; }
    bool isClientReady() const { return clientReady; }
    void setClientReady(bool ready) { clientReady = ready; }

    // Next complete frame received from the app, parsed (false: none waiting)
    bool getPendingCommand(RobotCommand &cmdOut, InputEvent &eventOut, JsonDocument &rawDocOut);
    // Queue a frame for the app; never blocks. The chunks go out from update(), paced.
    void sendTx(const String &data);                     // responses and events: kept in order
    void sendStream(uint8_t key, const String &data);    // telemetry: only the latest per key is kept
    uint8_t txChunkBytes() const;                         // usable notification payload

    // BLEServerCallbacks overrides
    void onConnect(BLEServer *server) override;
    void onDisconnect(BLEServer *server) override;
    void onMtuChanged(BLEServer *server, esp_ble_gatts_cb_param_t *param) override;

    // BLECharacteristicCallbacks overrides
    void onWrite(BLECharacteristic *characteristic) override;

private:
    BLEServer *pServer = nullptr;
    BLECharacteristic *pRxCharacteristic = nullptr;
    BLECharacteristic *pTxCharacteristic = nullptr;

    bool deviceConnected = false;
    bool clientReady = false;

    // Receive runs on the BLE task, everything else on the loop: rx is guarded by a spinlock.
    // tx is touched by the loop only (the BLE task just asks for a reset).
    RxFrameAssembler rx;
    TxFrameQueue tx;
    portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
    volatile bool txResetRequested = false;
    volatile uint16_t mtu = 0; // 0 = not reported yet
    uint32_t lastTxMs = 0;
};

#endif // BLE_MANAGER_H
