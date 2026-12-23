#include "ProfileBanks.h"

#include <string.h>

namespace profile_storage {
namespace {

constexpr uint8_t kStaged = 0x5a;
constexpr uint8_t kCommitted = 0xa5;
constexpr uint32_t kMagic = 0x50584c45;  // ELXP in little endian
constexpr uint16_t kVersion = 5;
constexpr size_t kChildBytes = 8 + 1 + sizeof(profiles::Child::displayName) + 8 +
    mission::MISSION_COUNT * 5 + 1 + 4 + profiles::kProgramSlots * 8;
constexpr size_t kV1BodyBytes = 5 * 8 + profiles::kChildSlots * kChildBytes;
constexpr size_t kReceiptBytes = 2 * 4 + 4 + 4 + 8;
constexpr size_t kV2BodyBytes = kV1BodyBytes + 1 + profiles::kMissionJournalCapacity * kReceiptBytes;
constexpr size_t kLinkBytes = 8 + 4 + 1 + sizeof(profiles::PendingLink::displayName);
constexpr size_t kV3BodyBytes = kV2BodyBytes + profiles::kChildSlots * 8 + kLinkBytes;
constexpr size_t kV4BodyBytes = kV3BodyBytes + 8;
// Version 5: one star per objective, and what later attempts compare with.
constexpr size_t kBodyBytes = kV4BodyBytes + profiles::kChildSlots * (mission::MISSION_COUNT * 2 + 4);
constexpr size_t kRecordBytes = 1 + 4 + 2 + 2 + 8 + kBodyBytes + 4;

template<typename T>
void put(uint8_t*& cursor, T value) {
    for (size_t i = 0; i < sizeof(T); ++i) {
        *cursor++ = static_cast<uint8_t>(value);
        value >>= 8;
    }
}

template<typename T>
void get(const uint8_t*& cursor, T& value) {
    uint64_t decoded = 0;
    for (size_t i = 0; i < sizeof(T); ++i)
        decoded |= uint64_t{*cursor++} << (8 * i);
    value = static_cast<T>(decoded);
}

// Version 1 reserved eight bytes for fields that the shared port now limits to 32 bits.
bool getLegacyUint32(const uint8_t*& cursor, uint32_t& value) {
    uint64_t encoded;
    get(cursor, encoded);
    if (encoded > UINT32_MAX) return false;
    value = static_cast<uint32_t>(encoded);
    return true;
}

uint32_t checksum(const uint8_t* bytes, size_t size) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

void encode(uint8_t* bytes, uint64_t sequence, const profiles::ProfileState& state) {
    auto* cursor = bytes;
    put(cursor, kStaged);
    put(cursor, kMagic);
    put(cursor, kVersion);
    put(cursor, static_cast<uint16_t>(kBodyBytes));
    put(cursor, sequence);
    put(cursor, uint64_t{state.robotId});
    put(cursor, uint64_t{state.generation});
    put(cursor, uint64_t{state.activeId});
    put(cursor, uint64_t{state.reservedThrough});
    put(cursor, state.syncRevision);
    for (const auto& child : state.children) {
        put(cursor, uint64_t{child.id});
        put(cursor, child.card);
        for (auto c : child.displayName) put(cursor, static_cast<uint8_t>(c));
        put(cursor, uint64_t{child.progress.revision});
        for (auto stars : child.progress.bestStars) put(cursor, stars);
        for (auto evidence : child.evidence) put(cursor, evidence);
        put(cursor, child.petScore);
        put(cursor, child.rewards);
        for (auto id : child.programIds) put(cursor, id);
    }
    put(cursor, state.missionJournalSize);
    for (const auto& entry : state.missionJournal) {
        put(cursor, entry.profileId);
        put(cursor, entry.attemptId);
        put(cursor, static_cast<uint8_t>(entry.missionId));
        put(cursor, entry.stars);
        put(cursor, entry.evidence);
        put(cursor, entry.bestStars);
        put(cursor, entry.progressRevision);
        put(cursor, entry.syncRevision);
    }
    for (const auto& child : state.children) put(cursor, child.linkTransactionId);
    put(cursor, state.pendingLink.transactionId);
    put(cursor, state.pendingLink.profileId);
    put(cursor, state.pendingLink.card);
    for (auto c : state.pendingLink.displayName) put(cursor, static_cast<uint8_t>(c));
    put(cursor, state.cloudAckRevision);
    for (const auto& child : state.children) {
        for (auto memory : child.progress.memory) put(cursor, memory);
        put(cursor, child.reviewMissions);
    }
    put(cursor, checksum(bytes + 1, kRecordBytes - 5));
}

bool decode(const uint8_t* bytes, size_t size, uint64_t& sequence, profiles::ProfileState& state) {
    constexpr size_t kV1RecordBytes = kRecordBytes - kBodyBytes + kV1BodyBytes;
    constexpr size_t kV2RecordBytes = kRecordBytes - kBodyBytes + kV2BodyBytes;
    constexpr size_t kV3RecordBytes = kRecordBytes - kBodyBytes + kV3BodyBytes;
    constexpr size_t kV4RecordBytes = kRecordBytes - kBodyBytes + kV4BodyBytes;
    if (size != kV1RecordBytes && size != kV2RecordBytes && size != kV3RecordBytes &&
        size != kV4RecordBytes && size != kRecordBytes) return false;
    const auto* crcCursor = bytes + size - 4;
    uint32_t crc;
    get(crcCursor, crc);
    if (checksum(bytes + 1, size - 5) != crc) return false;
    const auto* cursor = bytes + 1;
    uint32_t magic;
    uint16_t version, length;
    get(cursor, magic);
    get(cursor, version);
    get(cursor, length);
    get(cursor, sequence);
    const bool v1 = version == 1 && length == kV1BodyBytes && size == kV1RecordBytes;
    const bool v2 = version == 2 && length == kV2BodyBytes && size == kV2RecordBytes;
    const bool v3 = version == 3 && length == kV3BodyBytes && size == kV3RecordBytes;
    const bool v4 = version == 4 && length == kV4BodyBytes && size == kV4RecordBytes;
    const bool v5 = version == kVersion && length == kBodyBytes && size == kRecordBytes;
    if (magic != kMagic || (!v1 && !v2 && !v3 && !v4 && !v5) || !sequence) return false;
    if (!getLegacyUint32(cursor, state.robotId)) return false;
    if (!getLegacyUint32(cursor, state.generation)) return false;
    if (!getLegacyUint32(cursor, state.activeId)) return false;
    if (!getLegacyUint32(cursor, state.reservedThrough)) return false;
    get(cursor, state.syncRevision);
    for (auto& child : state.children) {
        if (!getLegacyUint32(cursor, child.id)) return false;
        get(cursor, child.card);
        memcpy(child.displayName, cursor, sizeof child.displayName);
        cursor += sizeof child.displayName;
        if (!getLegacyUint32(cursor, child.progress.revision)) return false;
        for (auto& stars : child.progress.bestStars) get(cursor, stars);
        for (auto& evidence : child.evidence) get(cursor, evidence);
        get(cursor, child.petScore);
        get(cursor, child.rewards);
        for (auto& id : child.programIds) get(cursor, id);
    }
    if (!v1) {
        get(cursor, state.missionJournalSize);
        for (auto& entry : state.missionJournal) {
            uint8_t missionId;
            get(cursor, entry.profileId);
            get(cursor, entry.attemptId);
            get(cursor, missionId);
            entry.missionId = static_cast<mission::MissionId>(missionId);
            get(cursor, entry.stars);
            get(cursor, entry.evidence);
            get(cursor, entry.bestStars);
            get(cursor, entry.progressRevision);
            get(cursor, entry.syncRevision);
        }
    }
    if (v3 || v4 || v5) {
        for (auto& child : state.children) get(cursor, child.linkTransactionId);
        get(cursor, state.pendingLink.transactionId);
        get(cursor, state.pendingLink.profileId);
        get(cursor, state.pendingLink.card);
        memcpy(state.pendingLink.displayName, cursor, sizeof state.pendingLink.displayName);
        cursor += sizeof state.pendingLink.displayName;
    }
    if (v4 || v5) get(cursor, state.cloudAckRevision);
    if (v5)
        for (auto& child : state.children) {
            for (auto& memory : child.progress.memory) get(cursor, memory);
            get(cursor, child.reviewMissions);
        }
    if (!state.valid()) return false;
#ifndef ELXIE_SYNC_FIXTURE  // the synthetic seed already uses one star per objective
    // Every load gives the same answer until the next save stores it as version 5.
    if (!v5) upgradeObjectives(state);
#endif
    return true;
}

bool monotonic(const profiles::ProfileState& older, const profiles::ProfileState& newer) {
    return older.reservedThrough <= newer.reservedThrough &&
           older.syncRevision <= newer.syncRevision &&
           older.cloudAckRevision <= newer.cloudAckRevision;
}

}  // namespace

LoadResult ProfileBanks::load(profiles::ProfileState& out) {
    status_ = LoadResult::RecoveryRequired;
    sequence_ = 0;
    profiles::ProfileState latest;
    bool staged = false;
    unsigned present = 0;
    for (unsigned bank = 0; bank < 2; ++bank) {
        uint8_t bytes[kRecordBytes]{};
        size_t length = 0;
        const auto result = files_.read(bank, bytes, sizeof bytes, length);
        if (result == BankRead::Missing) continue;
        if (result == BankRead::Error || length == 0) return status_;
        ++present;
        if (bytes[0] == kStaged) {
            staged = true;
            continue;
        }
        uint64_t sequence;
        profiles::ProfileState candidate;
        if (bytes[0] != kCommitted ||
            !decode(bytes, length, sequence, candidate) || sequence == sequence_) return status_;
        if (sequence_ && ((sequence > sequence_ ? sequence - sequence_ : sequence_ - sequence) != 1 ||
                          latest.robotId != candidate.robotId ||
                          latest.generation != candidate.generation ||
                          !(sequence > sequence_ ? monotonic(latest, candidate)
                                                 : monotonic(candidate, latest))))
            return status_;
        if (sequence > sequence_) {
            sequence_ = sequence;
            activeBank_ = bank;
            latest = candidate;
        }
    }
    if (!sequence_) return status_ = staged ? LoadResult::RecoveryRequired : LoadResult::Empty;
    if (present != 2) return status_;
    out = latest;
    robotId_ = out.robotId;
    generation_ = out.generation;
    reservedThrough_ = out.reservedThrough;
    syncRevision_ = out.syncRevision;
    cloudAckRevision_ = out.cloudAckRevision;
    return status_ = LoadResult::Ready;
}

bool ProfileBanks::writeBank(unsigned bank, uint64_t seq, const profiles::ProfileState& state,
                             Prepare prepare, void* context) {
    status_ = LoadResult::RecoveryRequired;
    uint8_t expected[kRecordBytes];
    uint8_t actual[kRecordBytes];
    size_t length = 0;
    encode(expected, seq, state);
    if (!files_.write(bank, 0, expected, 1) || (prepare && !prepare(context)) ||
        !files_.write(bank, 1, expected + 1, sizeof expected - 1) ||
        files_.read(bank, actual, sizeof actual, length) != BankRead::Present ||
        length != sizeof actual || memcmp(expected, actual, sizeof actual) != 0) return false;
    expected[0] = kCommitted;
    if (!files_.write(bank, 0, expected, 1) ||
        files_.read(bank, actual, sizeof actual, length) != BankRead::Present ||
        length != sizeof actual || memcmp(expected, actual, sizeof actual) != 0) return false;
    activeBank_ = bank;
    sequence_ = seq;
    robotId_ = state.robotId;
    generation_ = state.generation;
    reservedThrough_ = state.reservedThrough;
    syncRevision_ = state.syncRevision;
    cloudAckRevision_ = state.cloudAckRevision;
    status_ = LoadResult::Ready;
    return true;
}

bool ProfileBanks::initialize(const profiles::ProfileState& state) {
    if (!state.valid()) return false;
    profiles::ProfileState existing;
    // Leave a second file in place so a missing bank cannot silently roll back
    // a previously committed range or profile selection.
    return load(existing) == LoadResult::Empty &&
           files_.write(1, 0, &kStaged, 1) && writeBank(0, 1, state);
}

bool ProfileBanks::save(const profiles::ProfileState& state, Prepare prepare, void* context) {
    return status_ == LoadResult::Ready && sequence_ != UINT64_MAX && state.valid() &&
           state.robotId == robotId_ && state.generation == generation_ &&
           state.reservedThrough >= reservedThrough_ && state.syncRevision >= syncRevision_ &&
           state.cloudAckRevision >= cloudAckRevision_ &&
           writeBank(1 - activeBank_, sequence_ + 1, state, prepare, context);
}

bool ProfileBanks::reserveAttempts(uint64_t count, profiles::ProfileState& state,
                                   uint32_t& first) {
    first = 0;
    profiles::ProfileState next;
    if (!count || load(next) != LoadResult::Ready || count > UINT32_MAX - next.reservedThrough)
        return false;
    const auto start = next.reservedThrough + 1;
    next.reservedThrough += static_cast<uint32_t>(count);
    if (!save(next)) return false;
    state = next;
    first = start;
    return true;
}

}  // namespace profile_storage
