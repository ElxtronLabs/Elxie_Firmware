#ifdef ELXIE_SYNC_FIXTURE
#include <Arduino.h>
#include "FixtureData.h"
#include "FixtureSync.h"
#include "../communication/BleManager.h"
#include "../communication/ProductProtocol.h"
#include "../storage/FlashVolume.h"
#include "../storage/ProfileBankFiles.h"

#include <string.h>

namespace {
class ReadOnlyRobot final : public product::Api {
public:
    const char* firmwareVersion() override { return "fixture-sync-1"; }
    product::State state() override { return {}; }
    product::Err startFreeRide(product::Activity&) override { return product::Err::CONTROL_DENIED; }
    product::Err stopFreeRide(product::Activity&) override { return product::Err::CONTROL_DENIED; }
    product::Err acquireControl(product::AcquireResult&) override { return product::Err::CONTROL_DENIED; }
    product::Err releaseControl(uint16_t, product::Owner&, product::Activity&) override {
        return product::Err::CONTROL_DENIED;
    }
    void drive(uint16_t, uint16_t, int16_t, int16_t) override {}
    void stop() override {}
    product::Err honk(uint16_t) override { return product::Err::CONTROL_DENIED; }
    product::Err setLedColor(uint8_t, uint8_t, uint8_t) override { return product::Err::CONTROL_DENIED; }
    product::SensorSample sensors() override { return {}; }
};

class FixtureSink final : public product::Sink {
public:
    explicit FixtureSink(BleManager& ble) : ble_(ble) {}
    void sendControl(const std::string& frame) override { ble_.sendTx(frame.c_str()); }
    void sendStream(uint8_t, const std::string&) override {}
private:
    BleManager& ble_;
};

BleManager ble;
FixtureSink sink(ble);
ReadOnlyRobot robot;
product::Protocol protocol;
profile_storage::ProfileBankFiles files(fixture::kDirectory);
profile_storage::ProfileBanks banks(files);
profiles::MissionStore store(banks);
fixture::FixtureSync fixtureSync(store);
bool ready = false;

void storageTask(void*) {
    for (;;) {
        store.service();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void serialCommand() {
    static char line[32];
    static size_t length = 0;
    static bool oversized = false;
    // Bound serial work during BLE operation.
    for (unsigned i = 0; i < 64 && Serial.available(); ++i) {
        const char c = static_cast<char>(Serial.read());
        if (c != '\n' && c != '\r') {
            if (length < sizeof line - 1) line[length++] = c;
            else oversized = true;
            continue;
        }
        line[length] = 0;
        if (!oversized && !strcmp(line, "fixture-maya-2")) {
            Serial.println(ready && store.requestFixtureAdvance()
                ? "FIXTURE update queued; use fixture-status to check the committed revision"
                : "FIXTURE update refused (unavailable, busy, or already applied)");
        } else if (!oversized && !strcmp(line, "fixture-status")) {
            profiles::SyncSnapshot snapshot;
            if (ready && store.syncSnapshot(fixture::kRobot, fixture::kGeneration, snapshot) == profiles::SyncRead::Ok)
                Serial.printf("FIXTURE revision=%llu maya=%u arun=%u\n",
                    static_cast<unsigned long long>(snapshot.cursor.revision),
                    static_cast<unsigned>(snapshot.children[0].progress.bestStars[0]),
                    static_cast<unsigned>(snapshot.children[1].progress.bestStars[0]));
            else Serial.println("FIXTURE storage unavailable");
        } else if (!oversized && !strcmp(line, "fixture-revoke")) {
            ble.discardReceivedFrames();
            protocol.onDisconnect();
            Serial.println("FIXTURE transfer revoked; send a new device.hello");
        }
        length = 0;
        oversized = false;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    // The fixture never mounts or opens the normal profile directory.
    // Format is permitted only after the full erased-partition check.
    const bool mounted = flash_storage::provisionErasedVolume() || flash_storage::mount();
    if (mounted && files.prepareDirectory()) {
        profiles::ProfileState existing;
        if (banks.load(existing) == profile_storage::LoadResult::Empty)
            banks.initialize(fixture::seed());
        ready = store.begin() &&
                xTaskCreate(storageTask, "fixtureStorage", 6144, nullptr, tskIDLE_PRIORITY + 1, nullptr) == pdPASS;
    }
    protocol.begin(&robot, &sink);
    if (ready) protocol.attachFixture(&fixtureSync);
    else Serial.println("FIXTURE storage unavailable; capability disabled");
    ble.begin(fixture::kDeviceName);
}

void loop() {
    ble.update();
    static uint32_t connections = 0;
    static bool connected = false;
    if (connections != ble.connectionCount() || connected != ble.isConnected()) {
        connections = ble.connectionCount();
        connected = ble.isConnected();
        protocol.onDisconnect();
    }
    char frame[RxFrameAssembler::MAX_FRAME + 1];
    size_t size = 0;
    for (unsigned i = 0; i < RxFrameAssembler::QUEUE && ble.popFrame(frame, sizeof frame, size); ++i)
        protocol.onFrame(frame, millis());
    fixtureSync.tick(millis());
    serialCommand();
    delay(1);
}
#endif
