#include "communication/ProductProtocol.h"
#include "communication/FrameQueue.h"
#include "fixture/FixtureData.h"
#include "fixture/FixtureSync.h"
#include "storage/ProfileBankFiles.h"

#include <assert.h>
#include <string>
#include <string.h>

class BenchApi final : public product::Api {
public:
    unsigned calls = 0;
    const char* firmwareVersion() override { return "fixture-sync-1"; }
    product::State state() override { return {}; }
    product::Err startFreeRide(product::Activity&) override { ++calls; return product::Err::OK; }
    product::Err stopFreeRide(product::Activity&) override { ++calls; return product::Err::OK; }
    product::Err acquireControl(product::AcquireResult&) override { ++calls; return product::Err::OK; }
    product::Err releaseControl(uint16_t, product::Owner&, product::Activity&) override {
        ++calls; return product::Err::OK;
    }
    void drive(uint16_t, uint16_t, int16_t, int16_t) override { ++calls; }
    void stop() override { ++calls; }
    product::Err honk(uint16_t) override { ++calls; return product::Err::OK; }
    product::Err setLedColor(uint8_t, uint8_t, uint8_t) override { ++calls; return product::Err::OK; }
    product::SensorSample sensors() override { return {}; }
};

class Capture final : public product::Sink {
public:
    std::string response;
    void sendControl(const std::string& frame) override { response = frame; }
    void sendStream(uint8_t, const std::string&) override {}
};

static JsonDocument request(product::Protocol& protocol, Capture& capture, const char* type,
                            const char* name, const char* data, uint32_t now) {
    // Use the longest permitted correlation ID to test the real response budget.
    const std::string id(64, '"');
    JsonDocument request;
    request["v"] = 1;
    request["type"] = type;
    request["name"] = name;
    request["id"] = id;
    JsonDocument parsed;
    assert(!deserializeJson(parsed, data));
    request["data"] = parsed.as<JsonObject>();
    std::string input;
    serializeJson(request, input);
    capture.response.clear();
    protocol.onFrame(input.c_str(), now);
    assert(!capture.response.empty());
    TxFrameQueue queue;
    assert(queue.pushControl(capture.response.c_str(), capture.response.size()));
    JsonDocument response;
    assert(!deserializeJson(response, capture.response));
    assert(response["type"] == "res" && response["id"] == id);
    return response;
}

static const char* hello = R"({"client":{"name":"ui","version":"1"},"protocol":{"major":1,"minor":0}})";

static JsonDocument page(product::Protocol& protocol, Capture& sink, const std::string& transfer,
                         unsigned index, uint32_t now) {
    auto args = std::string("{\"transferId\":\"") + transfer + "\",\"index\":" + std::to_string(index) + "}";
    return request(protocol, sink, "query", "sync.fixture.page", args.c_str(), now);
}

static JsonDocument ack(product::Protocol& protocol, Capture& sink, const std::string& transfer, uint32_t now) {
    const auto args = std::string("{\"transferId\":\"") + transfer + "\"}";
    return request(protocol, sink, "cmd", "sync.fixture.ackLocal", args.c_str(), now);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    profile_storage::ProfileBankFiles files(argv[1]);
    profile_storage::ProfileBanks banks(files);
    assert(banks.initialize(fixture::seed()));
    profiles::MissionStore store(banks);
    assert(store.begin());
    fixture::FixtureSync sync(store);
    BenchApi api;
    Capture sink;
    product::Protocol protocol;
    protocol.begin(&api, &sink);
    protocol.attachFixture(&sync);

    auto response = request(protocol, sink, "query", "sync.fixture.begin", "{}", 0);
    assert(response["error"]["code"] == "INVALID_STATE");
    response = request(protocol, sink, "cmd", "device.hello", hello, 1);
    assert(response["data"]["capabilities"].size() == 1);
    assert(response["data"]["capabilities"][0] == fixture::kCapability);
    response = request(protocol, sink, "cmd", "control.acquire", "{}", 2);
    assert(response["error"]["code"] == "CONTROL_DENIED" && !api.calls);
    response = request(protocol, sink, "query", "sync.fixture.begin", "{}", 3);
    const std::string first = response["data"]["transferId"].as<const char*>();
    assert(response["data"]["pageCount"] == 2 && response["data"]["activeProfileId"] == "101");
    assert(response["data"]["revision"] == "9007199254740993");
    assert(ack(protocol, sink, first, 4)["error"]["code"] == "INVALID_STATE");
    assert(page(protocol, sink, first, 1, 5)["error"]["code"] == "INVALID_STATE");
    response = page(protocol, sink, first, 0, 6);
    assert(response["data"]["profile"]["stars"] == 1 && response["data"]["profile"]["petScore"] == 17);
    assert(response["data"]["profile"]["name"].isNull());
    assert(page(protocol, sink, first, 0, 7)["data"]["index"] == 0);

    assert(store.requestFixtureAdvance());
    store.service();
    response = page(protocol, sink, first, 1, 8);
    assert(response["data"]["profile"]["stars"] == 3 && response["data"]["profile"]["petScore"] == 63);
    assert(response["data"]["revision"] == "9007199254740993");  // pinned across the flash update
    assert(ack(protocol, sink, first, 9)["data"]["accepted"] == true);
    assert(ack(protocol, sink, first, 10)["data"]["accepted"] == true);

    protocol.onDisconnect();
    assert(page(protocol, sink, first, 0, 11)["error"]["code"] == "INVALID_STATE");
    assert(request(protocol, sink, "cmd", "device.hello", hello, 12)["ok"] == true);
    assert(page(protocol, sink, first, 0, 13)["error"]["code"] == "SESSION_EXPIRED");
    response = request(protocol, sink, "query", "sync.fixture.begin", "{}", 14);
    const std::string next = response["data"]["transferId"].as<const char*>();
    assert(first != next);
    response = page(protocol, sink, next, 0, 15);
    assert(response["data"]["profile"]["stars"] == 2 && response["data"]["revision"] == "9007199254740994");
    assert(page(protocol, sink, next, 1, 30015)["error"]["code"] == "SESSION_EXPIRED");

    profile_storage::ProfileBanks afterReboot(files);
    profiles::ProfileState restored;
    assert(afterReboot.load(restored) == profile_storage::LoadResult::Ready);
    assert(fixture::matches(restored) && restored.children[0].progress.bestStars[0] == 2);
    assert(!restored.cloudAckRevision && !restored.missionJournalSize);
    profiles::MissionStore rebooted(afterReboot);
    assert(rebooted.begin() && !rebooted.requestFixtureAdvance());
}
