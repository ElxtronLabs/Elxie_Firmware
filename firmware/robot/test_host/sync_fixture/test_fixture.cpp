#include "communication/ProductProtocol.h"
#include "communication/FrameQueue.h"
#include "fixture/FixtureData.h"
#include "fixture/FixtureSync.h"
#include "fixture/FixtureCompanion.h"
#include <vector>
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
    std::vector<std::string> controls, streams;
    void sendControl(const std::string& frame) override { response = frame; controls.push_back(frame); }
    void sendStream(uint8_t, const std::string& frame) override { streams.push_back(frame); }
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

// The same fixture adapter is used on the board and here; only disk scheduling/entropy differ.
class MemoryBanks final : public profile_storage::BankFiles {
public:
    std::vector<uint8_t> bytes[2];
    bool failWrites = false;
    profile_storage::BankRead read(unsigned bank, uint8_t* out, size_t capacity, size_t& length) override {
        length = bytes[bank].size();
        if (!length) return profile_storage::BankRead::Missing;
        if (length > capacity) return profile_storage::BankRead::Error;
        memcpy(out, bytes[bank].data(), length);
        return profile_storage::BankRead::Present;
    }
    bool write(unsigned bank, size_t offset, const uint8_t* data, size_t length) override {
        if (failWrites) return false;
        if (bytes[bank].size() < offset + length) bytes[bank].resize(offset + length);
        memcpy(bytes[bank].data() + offset, data, length);
        return true;
    }
};

static uint64_t transaction() { static uint64_t value = 123; return ++value; }

static void companionFlow() {
    MemoryBanks files;
    profile_storage::ProfileBanks banks(files);
    profiles::ProfileState empty{fixture::kRobot, fixture::kGeneration};
    empty.syncRevision = fixture::kSeedRevision;
    assert(banks.initialize(empty));
    profile_storage::ProfileRegistration registration(banks, fixture::kCardMask);
    profiles::MissionStore store(banks, nullptr, &registration);
    assert(store.begin());
    fixture::FixtureCompanion api(store, transaction);
    fixture::FixtureSync legacy(store);
    Capture sink;
    product::Protocol protocol;
    protocol.begin(&api, &sink);
    protocol.attachFixture(&legacy);
    uint32_t now = 0;
    auto call = [&](const char* type, const char* name, const std::string& data) {
        api.setTime(++now);
        sink.controls.clear();
        return request(protocol, sink, type, name, data.c_str(), now);
    };
    auto pump = [&] {
        for (unsigned i = 0; i < 8; ++i) {
            store.service();
            api.service(protocol, ++now);
            protocol.tick(now);
        }
    };
    auto commit = [&](const std::string& link, const char* id, const char* name) {
        sink.controls.clear();
        const std::string input = "{\"v\":1,\"type\":\"cmd\",\"id\":\"link\",\"name\":\"profile.link\",\"data\":{\"linkId\":\"" +
            link + "\",\"profileId\":\"" + id + "\",\"name\":\"" + name + "\"}}";
        api.setTime(++now);
        protocol.onFrame(input.c_str(), now);
        pump();
        JsonDocument result;
        unsigned replies = 0;
        for (const auto& frame : sink.controls) {
            assert(frame.size() <= TxFrameQueue::MAX_FRAME);
            JsonDocument parsed;
            assert(!deserializeJson(parsed, frame));
            if (parsed["type"] == "res" && parsed["id"] == "link") { result = parsed; ++replies; }
        }
        assert(replies == 1);
        return result;
    };
    auto hasEvent = [&] {
        for (const auto& frame : sink.controls) {
            JsonDocument parsed;
            assert(!deserializeJson(parsed, frame));
            if (parsed["name"] == "profile.changed") return true;
        }
        return false;
    };

    // An unavailable store cannot advertise companion support.
    auto response = call("cmd", "device.hello", hello);
    assert(response["data"]["capabilities"].size() == 1);
    api.enable(true);
    response = call("cmd", "device.hello", hello);
    assert(response["data"]["capabilities"].size() == 5);
    response = call("query", "device.getState", "{}");
    assert(response["data"]["activity"] == "idle" && response["data"]["owner"] == "none");
    assert(response["data"]["companion"]["robotId"] == "4242001");
    assert(response["data"]["companion"]["name"] == fixture::kDeviceName);
    assert(response["data"]["companion"]["activeProfileId"].isNull());
    protocol.tick(++now);
    assert(sink.streams.empty());
    response = call("query", "sync.begin", R"({"generation":null,"cursors":[]})");
    const auto emptySync = response["data"]["syncId"].as<std::string>();
    assert(response["data"]["profiles"].size() == 0);
    assert(call("cmd", "sync.finish", "{\"syncId\":\"" + emptySync + "\"}")["ok"] == true);
    protocol.tick(++now);
    assert(sink.streams.size() == 1);
    protocol.onDisconnect();
    sink.streams.clear();
    call("cmd", "device.hello", hello);
    pump();
    assert(sink.streams.empty());
    assert(call("cmd", "profile.beginLink", "{}")["error"]["code"] == "CARD_NOT_PRESENT");
    assert(api.insertCard(-2));
    assert(call("cmd", "profile.beginLink", "{}")["error"]["code"] == "CARD_NOT_PRESENT");
    assert(!api.insertCard(1));
    assert(api.insertCard(12));
    response = call("cmd", "profile.beginLink", "{}");
    const auto firstLink = response["data"]["linkId"].as<std::string>();
    assert(call("cmd", "profile.beginLink", "{}")["data"]["linkId"] == firstLink);
    assert(api.insertCard(13));
    assert(call("cmd", "profile.beginLink", "{}")["error"]["code"] == "BUSY");
    assert(commit(firstLink, "101", "Maya")["error"]["code"] == "CARD_CHANGED");
    assert(api.insertCard(12));
    files.failWrites = true;
    assert(commit(firstLink, "101", "Maya")["error"]["code"] == "STORAGE_FAILURE");
    assert(!hasEvent() && api.companion().activeProfileId == 0);
    files.failWrites = false;
    assert(commit(firstLink, "101", "Maya")["ok"] == true);
    assert(hasEvent());
    assert(api.companion().activeProfileId == 101);
    protocol.onDisconnect();
    call("cmd", "device.hello", hello);
    assert(commit(firstLink, "101", "Maya")["ok"] == true); // lost reply/reconnect
    assert(!hasEvent());
    assert(commit(firstLink, "101", "Other")["error"]["code"] == "INVALID_PROFILE");
    assert(call("cmd", "profile.beginLink", "{}")["error"]["code"] == "CARD_IN_USE");
    assert(api.insertCard(13));
    response = call("cmd", "profile.beginLink", "{}");
    const auto secondLink = response["data"]["linkId"].as<std::string>();
    assert(commit(secondLink, "202", "Arun")["ok"] == true);
    // A second link must not itself switch the active child.
    assert(api.companion().activeProfileId == 101);
    assert(api.insertCard(13));
    pump();
    assert(api.companion().activeProfileId == 202);
    assert(api.insertCard(31));
    assert(call("cmd", "profile.beginLink", "{}")["error"]["code"] == "PROFILE_LIMIT");

    // Empty progress transfers and cloud confirmation use the normal companion operations.
    response = call("query", "sync.begin", R"({"generation":null,"cursors":[]})");
    const auto syncId = response["data"]["syncId"].as<std::string>();
    const auto revision = response["data"]["throughRevision"].as<std::string>();
    const auto generation = response["data"]["generation"].as<std::string>();
    assert(response["data"]["profiles"].size() == 2);
    assert(response["data"]["profiles"][0]["recordCount"] == 0);
    assert(call("cmd", "sync.finish", "{\"syncId\":\"" + syncId + "\"}")["ok"] == true);
    protocol.tick(++now);
    assert(sink.streams.size() == 1);
    for (const char* child : {"101", "202"}) {
        assert(call("cmd", "sync.ackCloud", "{\"generation\":\"" + generation +
            "\",\"profileId\":\"" + child + "\",\"throughRevision\":\"" + revision + "\"}")["ok"] == true);
    }
    pump();
    profiles::SyncCursor cloud;
    assert(store.syncCloudHead(fixture::kRobot, cloud) == profiles::SyncRead::Ok);
    assert(std::to_string(cloud.revision) == revision);
    assert(api.insertCard(12));
    sink.controls.clear();
    pump();
    assert(hasEvent() && api.companion().activeProfileId == 101);
    const auto selectedRevision = api.companion().selectionRevision;
    sink.controls.clear();
    pump();
    assert(!hasEvent() && api.companion().selectionRevision == selectedRevision);
    assert(api.insertCard(-1));
    pump();
    assert(api.companion().activeProfileId == 101);
    assert(call("cmd", "control.acquire", "{}")["error"]["code"] == "CONTROL_DENIED");
    assert(call("cmd", "telemetry.subscribe", R"({"groups":["status"]})")["error"]["code"] == "INVALID_STATE");
    assert(call("cmd", "telemetry.subscribe", R"({"groups":["sensors"]})")["error"]["code"] == "INVALID_STATE");
    protocol.onDisconnect();
    call("cmd", "device.hello", hello);
    assert(call("cmd", "sync.finish", "{\"syncId\":\"" + syncId + "\"}")["error"]["code"] == "TRANSFER_EXPIRED");
    profile_storage::ProfileBanks rebootBanks(files);
    profile_storage::ProfileRegistration rebootRegistration(rebootBanks, fixture::kCardMask);
    profiles::MissionStore reboot(rebootBanks, nullptr, &rebootRegistration);
    assert(reboot.begin());
    assert(reboot.active().profileId == 101);
    assert(reboot.syncCloudHead(fixture::kRobot, cloud) == profiles::SyncRead::Ok);
    assert(std::to_string(cloud.revision) == revision);
}

static void seededCompanionFlow() {
    MemoryBanks files;
    profile_storage::ProfileBanks banks(files);
    auto seed = fixture::seed();
    // Exercise loading older fixture banks, not just creating the new seed.
    for (auto& child : seed.children) child.evidence[0] = 0;
    assert(banks.initialize(seed));
    profile_storage::ProfileRegistration registration(banks, fixture::kCardMask);
    profiles::MissionStore store(banks, nullptr, &registration);
    assert(store.begin());
    fixture::FixtureCompanion api(store, transaction);
    api.enable(true);
    Capture sink;
    product::Protocol protocol;
    protocol.begin(&api, &sink);
    uint32_t now = 0;
    auto call = [&](const char* type, const char* name, const std::string& data) {
        return request(protocol, sink, type, name, data.c_str(), ++now);
    };
    call("cmd", "device.hello", hello);
    auto response = call("query", "sync.begin", R"({"generation":null,"cursors":[]})");
    const auto syncId = response["data"]["syncId"].as<std::string>();
    const auto through = response["data"]["throughRevision"].as<std::string>();
    assert(response["data"]["profiles"].size() == ELXIE_FIXTURE_PROFILE_COUNT);
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT > 0)
        assert(call("cmd", "sync.finish", "{\"syncId\":\"" + syncId + "\"}")["error"]["code"] == "INVALID_STATE");
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT == 2) {
        assert(api.insertCard(13));
        api.service(protocol, ++now);
        store.service();
        api.service(protocol, ++now);
        assert(api.companion().activeProfileId == 202);
    }
    for (int i = 0; i < ELXIE_FIXTURE_PROFILE_COUNT; ++i) {
        const auto id = i == 0 ? "101" : "202";
        response = call("query", "sync.page", "{\"syncId\":\"" + syncId +
            "\",\"profileId\":\"" + id + "\",\"index\":0}");
        assert(response["ok"] == true);
        assert(response["data"]["record"]["missionId"] == "1.1");
        assert(response["data"]["record"]["revision"] == through); // pinned across selection write
        assert(response["data"]["record"]["bestStars"] == (i == 0 ? 1 : 3));
        assert(response["data"]["record"]["objectives"]["completion"] == true);
        assert(response["data"]["record"]["objectives"]["anotherApproach"] == (i != 0));
        assert(response["data"]["record"]["objectives"]["bonus"] == (i != 0));
    }
    assert(call("cmd", "sync.finish", "{\"syncId\":\"" + syncId + "\"}")["ok"] == true);
    // A cursor at the current head is a valid zero-record delta for each child.
    const auto current = std::to_string(api.companion().selectionRevision);
    std::string cursors = "[";
    for (int i = 0; i < ELXIE_FIXTURE_PROFILE_COUNT; ++i) {
        if (i) cursors += ",";
        cursors += "{\"profileId\":\"" + std::string(i == 0 ? "101" : "202") + "\",\"revision\":\"" + current + "\"}";
    }
    cursors += "]";
    response = call("query", "sync.begin", "{\"generation\":\"" + std::to_string(fixture::kGeneration) + "\",\"cursors\":" + cursors + "}");
    const JsonArray entries = response["data"]["profiles"].as<JsonArray>();
    for (JsonObject entry : entries) {
        assert(entry["mode"] == "delta" && entry["recordCount"] == 0);
    }
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT == 2) {
        // Failed saves cannot emit a selected-child event or alter the committed selection.
        sink.controls.clear();
        files.failWrites = true;
        assert(api.insertCard(12));
        api.service(protocol, ++now);
        store.service();
        api.service(protocol, ++now);
        assert(api.companion().activeProfileId == 202 && sink.controls.empty());
        files.failWrites = false;
    }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    companionFlow();
    seededCompanionFlow();
    if constexpr (ELXIE_FIXTURE_PROFILE_COUNT != 2) return 0;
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
