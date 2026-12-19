#ifdef ELXIE_SYNC_FIXTURE
#include "FixtureSync.h"
#include "FixtureData.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

namespace fixture {
namespace {
constexpr uint32_t kIdleLimitMs = 30000;

void decimal(JsonObject out, const char* key, uint64_t value) {
    char digits[21];
    snprintf(digits, sizeof digits, "%" PRIu64, value);
    out[key] = static_cast<const char*>(digits);
}

void metadata(JsonObject out, const profiles::SyncTransfer& transfer, uint32_t epoch) {
    decimal(out, "robotId", transfer.cursor.robotId);
    decimal(out, "generation", transfer.cursor.generation);
    decimal(out, "revision", transfer.cursor.revision);
    decimal(out, "transferId", (uint64_t{epoch} << 32) | transfer.id);
}
}  // namespace

void FixtureSync::hello() {
    close();
    enabled_ = true;
}

void FixtureSync::close() {
    enabled_ = false;
    epoch_ = 0;
    transfer_ = {};
    session_.close();
}

void FixtureSync::tick(uint32_t now) {
    if (epoch_ && now - lastRequest_ >= kIdleLimitMs) {
        epoch_ = 0;
        transfer_ = {};
        session_.close();
    }
}

const char* FixtureSync::handle(const char* name, JsonObjectConst data, JsonObject out, uint32_t now) {
    tick(now);
    if (!enabled_) return "INVALID_STATE";
    if (!strcmp(name, "sync.fixture.begin")) {
        if (data.size()) return "INVALID_MESSAGE";
        // Each begin gets a new epoch so an old transfer cannot name a new one.
        if (counter_ == UINT32_MAX) return "INVALID_STATE";
        epoch_ = 0;
        transfer_ = {};
        const auto epoch = ++counter_;
        if (session_.open(epoch, kRobot) != profiles::SyncRead::Ok) return "INVALID_STATE";
        if (session_.start(epoch, nullptr, transfer_) != profiles::SyncRead::Ok ||
            transfer_.childCount != 2 || transfer_.receiptCount != 0) {
            session_.close();
            epoch_ = 0;
            transfer_ = {};
            return "INVALID_STATE";
        }
        epoch_ = epoch;
        lastRequest_ = now;
        metadata(out, transfer_, epoch_);
        out["pageCount"] = transfer_.pageCount;
        if (transfer_.activeProfileId) decimal(out, "activeProfileId", transfer_.activeProfileId);
        else out["activeProfileId"] = nullptr;
        return nullptr;
    }

    const bool page = !strcmp(name, "sync.fixture.page");
    const char* token = data["transferId"].as<const char*>();
    if (!token || data.size() != (page ? 2 : 1)) return "INVALID_MESSAGE";
    if (!epoch_) return "SESSION_EXPIRED";
    char expected[21];
    snprintf(expected, sizeof expected, "%" PRIu64, (uint64_t{epoch_} << 32) | transfer_.id);
    if (strcmp(token, expected)) return "SESSION_EXPIRED";

    if (page) {
        if (!data["index"].is<uint8_t>() || data["index"].as<uint8_t>() >= transfer_.pageCount)
            return "INVALID_MESSAGE";
        const auto index = data["index"].as<uint8_t>();
        profiles::SyncPage value;
        if (session_.page(epoch_, transfer_.id, index, value) != profiles::SyncRead::Ok ||
            value.kind != profiles::SyncPage::Kind::Child) return "INVALID_STATE";
        metadata(out, transfer_, epoch_);
        out["index"] = index;
        auto profile = out["profile"].to<JsonObject>();
        decimal(profile, "id", value.child.profileId);
        profile["stars"] = value.child.progress.bestStars[0];
        profile["petScore"] = value.child.petScore;
    } else {
        profiles::SyncCursor received;
        if (!session_.acknowledgeLocal(epoch_, transfer_.id, received)) return "INVALID_STATE";
        metadata(out, transfer_, epoch_);
        out["accepted"] = true;
    }
    lastRequest_ = now;
    return nullptr;
}
}  // namespace fixture
#endif
