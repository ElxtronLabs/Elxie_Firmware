#pragma once

#ifdef ELXIE_SYNC_FIXTURE
#include <ArduinoJson.h>
#include "../profiles/OfflineSyncSession.h"

namespace fixture {
inline constexpr char kCapability[] = "sync.fixture.v1";

class FixtureSync {
public:
    explicit FixtureSync(profiles::MissionStore& store) : session_(store) {}

    void hello();
    void close();
    // Returns an error code, or nullptr on success.
    const char* handle(const char* name, JsonObjectConst data, JsonObject response, uint32_t now);
    void tick(uint32_t now);

private:
    profiles::OfflineSyncSession session_;
    profiles::SyncTransfer transfer_{};
    uint32_t epoch_ = 0;
    uint32_t counter_ = 0;
    uint32_t lastRequest_ = 0;
    bool enabled_ = false;
};
}  // namespace fixture
#endif
