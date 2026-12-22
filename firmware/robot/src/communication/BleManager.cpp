#include "BleManager.h"
#include "../blocks/blocks.h"

#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_CHAR_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_CHAR_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

static const uint8_t TX_CHUNK_MAX = 150;      // the size the app has always been sent
static const uint32_t TX_CHUNK_GAP_MS = 15;   // pause between notifications, as before

namespace
{
BLE2902 *s_txCccd = nullptr; // cleared per connection so each client must subscribe itself
} // namespace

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
    s_txCccd = new BLE2902();
    pTxCharacteristic->addDescriptor(s_txCccd);

    pRxCharacteristic = pService->createCharacteristic(
        NUS_CHAR_RX_UUID,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    pRxCharacteristic->setCallbacks(this);

    pService->start();

    // Elxie Blocks VM service on the same connection (src/blocks/ble_transport.cpp)
#ifndef ELXIE_SYNC_FIXTURE
    blocks::attachBle(pServer);
#endif

    BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(NUS_SERVICE_UUID);
    pAdvertising->setScanResponse(true);
#ifndef ELXIE_SYNC_FIXTURE
    blocks::configureAdvertising(pAdvertising, deviceName);
#else
    BLEAdvertisementData scanResponse;
    scanResponse.setName(deviceName);
    pAdvertising->setScanResponseData(scanResponse);
#endif
    pAdvertising->setMinPreferred(0x06);
    pAdvertising->setMinPreferred(0x12);
    BLEDevice::startAdvertising();

    Serial.println("[BLE] Nordic UART Service started & advertising (MTU 247 requested)");
}

void BleManager::onConnect(BLEServer *server)
{
    deviceConnected = true;
    connections = connections + 1;
    mtu = 0;
    if (s_txCccd) s_txCccd->setNotifications(false); // the new client must subscribe itself
    portENTER_CRITICAL(&rxMux);
    rx.reset();
    portEXIT_CRITICAL(&rxMux);
    txResetRequested = true;
    Serial.println("BLE Client connected.");
}

void BleManager::onDisconnect(BLEServer *server)
{
    deviceConnected = false;
    if (s_txCccd) s_txCccd->setNotifications(false);
    portENTER_CRITICAL(&rxMux);
    rx.reset(); // an incomplete frame never survives a disconnect
    portEXIT_CRITICAL(&rxMux);
    txResetRequested = true;
    Serial.println("BLE Client disconnected.");
#ifndef ELXIE_SYNC_FIXTURE
    blocks::onBleDisconnect();
#endif
    BLEDevice::startAdvertising();
}

void BleManager::onMtuChanged(BLEServer *server, esp_ble_gatts_cb_param_t *param)
{
    mtu = param->mtu.mtu;
#ifndef ELXIE_SYNC_FIXTURE
    blocks::onBleMtu(param->mtu.mtu);
#endif
}

// A notification carries at most MTU-3 bytes. Until the MTU is reported the old fixed size is
// used (it has always worked with the app); a smaller reported MTU shrinks it.
uint8_t BleManager::txChunkBytes() const
{
    const uint16_t m = mtu;
    if (m == 0)
#ifdef ELXIE_SYNC_FIXTURE
        return 20;
#else
        return TX_CHUNK_MAX;
#endif
    const int usable = (int)m - 3;
    if (usable < 20)
        return 20;
    return usable > TX_CHUNK_MAX ? TX_CHUNK_MAX : (uint8_t)usable;
}

void BleManager::onWrite(BLECharacteristic *characteristic)
{
    // BLE task: only split the bytes into frames; parsing and logging happen in the loop.
    const size_t len = characteristic->getLength();
    const uint8_t *data = characteristic->getData();
    if (len == 0 || data == nullptr)
        return;
    portENTER_CRITICAL(&rxMux);
    rx.feed(data, len);
    portEXIT_CRITICAL(&rxMux);
}

void BleManager::update()
{
    if (txResetRequested)
    {
        txResetRequested = false;
        tx.reset();
    }
    if (!deviceConnected || pTxCharacteristic == nullptr)
        return;
    const uint32_t now = millis();
    if (now - lastTxMs < TX_CHUNK_GAP_MS)
        return;
    uint8_t chunk[TX_CHUNK_MAX];
    const size_t n = tx.nextChunk(chunk, txChunkBytes());
    if (n == 0)
        return;
    pTxCharacteristic->setValue(chunk, n);
    pTxCharacteristic->notify();
    lastTxMs = now;
}

bool BleManager::popFrame(char *out, size_t cap, size_t &len)
{
    // A reconnect flags a TX reset from the BLE task. Apply it before any request of the new
    // connection is answered, or a reset left for the next update() erases the device.hello reply.
    if (txResetRequested)
    {
        txResetRequested = false;
        tx.reset();
    }
    portENTER_CRITICAL(&rxMux);
    const bool have = rx.pop(out, cap, len);
    portEXIT_CRITICAL(&rxMux);
    return have;
}

void BleManager::discardReceivedFrames()
{
    portENTER_CRITICAL(&rxMux);
    rx.reset();
    portEXIT_CRITICAL(&rxMux);
}

void BleManager::sendTx(const String &data)
{
    if (!deviceConnected)
        return;
    if (!tx.pushControl(data.c_str(), data.length()))
        Serial.println("[BLE TX] queue full or frame too large: frame dropped");
}

void BleManager::sendStream(uint8_t key, const String &data)
{
    if (!deviceConnected)
        return;
    tx.pushStream(key, data.c_str(), data.length()); // a busy or oversized sample is simply skipped
}
