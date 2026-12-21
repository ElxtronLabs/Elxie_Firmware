#ifdef ELXIE_SYNC_FIXTURE
#include <Arduino.h>
#include "FixtureData.h"
#include "FixtureSync.h"
#include "FixtureCompanion.h"
#include "../config/BoardConfig.h"
#include <esp_system.h>
#include "../communication/BleManager.h"
#include "../communication/ProductProtocol.h"
#include "../storage/FlashVolume.h"
#include "../storage/ProfileBankFiles.h"

#include <string.h>

namespace {
class FixtureSink final : public product::Sink {
public:
    explicit FixtureSink(BleManager& ble) : ble_(ble) {}
    void sendControl(const std::string& frame) override { ble_.sendTx(frame.c_str()); }
    void sendStream(uint8_t key, const std::string& frame) override { ble_.sendStream(key, frame.c_str()); }
private:
    BleManager& ble_;
};

BleManager ble;
FixtureSink sink(ble);
product::Protocol protocol;
profile_storage::ProfileBankFiles files(fixture::kDirectory);
profile_storage::ProfileBanks banks(files);
profile_storage::ProfileRegistration registration(banks, fixture::kCardMask);
profiles::MissionStore store(banks, nullptr, &registration);
uint64_t randomTransaction() { return (static_cast<uint64_t>(esp_random()) << 32) | esp_random(); }
fixture::FixtureCompanion robot(store, randomTransaction);
fixture::FixtureSync fixtureSync(store);
bool ready = false;

void storageTask(void*) {
    for (;;) {
        store.service();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void pollTouch(uint32_t now) {
    constexpr uint32_t debounceMs = 50;
    const bool touched = digitalRead(PIN_TOUCH) == HIGH;
    static bool sample = touched;
    static bool stable = touched;
    static uint32_t changedAt = now;
    if (sample != touched) {
        sample = touched;
        changedAt = now;
    }
    if (sample == stable || now - changedAt < debounceMs) return;
    stable = sample;
    if (!stable || !ready) return;

    const auto* state = store.stateView();
    if (!state || !state->children[0].id || !state->children[1].id) return;
    const auto& next = state->children[state->activeId == state->children[0].id ? 1 : 0];
    robot.insertCard(next.card);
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
        if (!oversized && (!strcmp(line, "fixture-card-12") || !strcmp(line, "fixture-card-13") ||
                           !strcmp(line, "fixture-card-31") || !strcmp(line, "fixture-card-none") ||
                           !strcmp(line, "fixture-card-unreadable"))) {
            const int8_t card = !strcmp(line, "fixture-card-12") ? 12 :
                                !strcmp(line, "fixture-card-13") ? 13 :
                                !strcmp(line, "fixture-card-31") ? 31 :
                                !strcmp(line, "fixture-card-none") ? -1 : -2;
            Serial.println(robot.insertCard(card) ? "FIXTURE virtual reader updated" : "FIXTURE reader unavailable");
        } else if (!oversized && !strcmp(line, "fixture-maya-2")) {
            Serial.println(ready && store.requestFixtureAdvance()
                ? "FIXTURE update queued; use fixture-status to check the committed revision"
                : "FIXTURE update refused (unavailable, busy, or already applied)");
        } else if (!oversized && !strcmp(line, "fixture-status")) {
            profiles::SyncSnapshot snapshot;
            if (ready && store.syncSnapshot(fixture::kRobot, fixture::kGeneration, snapshot) == profiles::SyncRead::Ok)
                Serial.printf("FIXTURE generation=%u revision=%llu active=%u profiles=%u\n",
                    static_cast<unsigned>(snapshot.cursor.generation),
                    static_cast<unsigned long long>(snapshot.cursor.revision),
                    static_cast<unsigned>(snapshot.activeProfileId),
                    static_cast<unsigned>(snapshot.childCount));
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
    pinMode(PIN_TOUCH, INPUT);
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
    robot.enable(ready);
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
    const uint32_t now = millis();
    robot.setTime(now);
    pollTouch(now);
    serialCommand();
    robot.service(protocol, now);
    char frame[RxFrameAssembler::MAX_FRAME + 1];
    size_t size = 0;
    for (unsigned i = 0; i < RxFrameAssembler::QUEUE && ble.popFrame(frame, sizeof frame, size); ++i)
        protocol.onFrame(frame, millis());
    fixtureSync.tick(millis());
    protocol.tick(millis());
    delay(1);
}
#endif
