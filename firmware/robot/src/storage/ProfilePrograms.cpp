#include "ProfilePrograms.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace profile_storage {
namespace {

static_assert(profiles::kProgramSlots == elx::LIMIT_NUM_SLOTS);

ProgramFileKey fileKey(const mission::ProfileInfo& owner, uint8_t slot, uint8_t copy) {
    return {owner.robotId, owner.generation, owner.profileId, slot, copy};
}

bool pathFor(char (&path)[256], const char* root, const ProgramFileKey& key) {
    if (key.slot >= profiles::kProgramSlots || (key.copy != 1 && key.copy != 2)) return false;
    const auto size = snprintf(path, sizeof path, "%s/p%08" PRIx32 "_%08" PRIx32 "_%08" PRIx32
                               "_%u_%u.elxb", root, key.robotId, key.generation, key.profileId,
                               static_cast<unsigned>(key.slot), static_cast<unsigned>(key.copy));
    return size > 0 && static_cast<size_t>(size) < sizeof path;
}

}  // namespace

ProgramResult ProfilePrograms::open(const mission::ProfileInfo& owner, profiles::ProfileState& state,
                                    profiles::Child*& child) {
    if (!owner.valid || !owner.profileId) return ProgramResult::Rejected;
    if (banks_.load(state) != LoadResult::Ready) return ProgramResult::RecoveryRequired;
    if (owner.robotId != state.robotId || owner.generation != state.generation ||
        owner.profileId != state.activeId) return ProgramResult::Rejected;
    for (auto& entry : state.children) {
        if (entry.id == owner.profileId) {
            child = &entry;
            return ProgramResult::Ok;
        }
    }
    return ProgramResult::Rejected;
}

ProgramResult ProfilePrograms::readCopy(const mission::ProfileInfo& owner, uint8_t slot, uint64_t copy,
                                        ProgramInfo& info) {
    info = {};
    if (!copy) return ProgramResult::Empty;
    if (copy > 2) return ProgramResult::RecoveryRequired;
    size_t length = 0;
    if (!files_.read(fileKey(owner, slot, static_cast<uint8_t>(copy)),
                     scratch_, sizeof scratch_, length) || length > sizeof scratch_)
        return ProgramResult::IoError;
    elx::Program program;
    if (elx::parseProgram(scratch_, length, program, syscalls_, events_) != elx::LoadError::OK)
        return ProgramResult::RecoveryRequired;
    info.size = length;
    memcpy(info.name, program.name, sizeof info.name);
    return ProgramResult::Ok;
}

ProgramResult ProfilePrograms::list(const mission::ProfileInfo& owner,
                                    ProgramInfo (&out)[profiles::kProgramSlots]) {
    for (auto& item : out) item = {};
    profiles::ProfileState state;
    profiles::Child* child = nullptr;
    const auto status = open(owner, state, child);
    if (status != ProgramResult::Ok) return status;
    ProgramInfo entries[profiles::kProgramSlots]{};
    for (uint8_t slot = 0; slot < profiles::kProgramSlots; ++slot) {
        const auto result = readCopy(owner, slot, child->programIds[slot], entries[slot]);
        if (result != ProgramResult::Ok && result != ProgramResult::Empty) return result;
    }
    for (uint8_t slot = 0; slot < profiles::kProgramSlots; ++slot) out[slot] = entries[slot];
    return ProgramResult::Ok;
}

ProgramResult ProfilePrograms::load(const mission::ProfileInfo& owner, uint8_t slot, uint8_t* out,
                                    size_t capacity, size_t& length) {
    length = 0;
    if (!out || slot >= profiles::kProgramSlots) return ProgramResult::Rejected;
    profiles::ProfileState state;
    profiles::Child* child = nullptr;
    const auto status = open(owner, state, child);
    if (status != ProgramResult::Ok) return status;
    ProgramInfo info;
    const auto result = readCopy(owner, slot, child->programIds[slot], info);
    if (result != ProgramResult::Ok) return result;
    if (capacity < info.size) return ProgramResult::Rejected;
    memcpy(out, scratch_, info.size);
    length = info.size;
    return ProgramResult::Ok;
}

bool ProfilePrograms::stage(void* context) {
    auto& job = *static_cast<ProgramWrite*>(context);
    auto& store = job.store;
    size_t length = 0;
    return store.files_.write(job.key, job.bytes, job.length) &&
           store.files_.read(job.key, store.scratch_, sizeof store.scratch_, length) &&
           length == job.length && memcmp(job.bytes, store.scratch_, length) == 0;
}

ProgramResult ProfilePrograms::save(const mission::ProfileInfo& owner, uint8_t slot,
                                    const uint8_t* bytes, size_t length) {
    elx::Program validated;
    if (!bytes || length > elx::LIMIT_MAX_PROGRAM_BYTES ||
        elx::parseProgram(bytes, length, validated, syscalls_, events_) != elx::LoadError::OK)
        return ProgramResult::Rejected;
    return update(owner, slot, bytes, length, false);
}

ProgramResult ProfilePrograms::erase(const mission::ProfileInfo& owner, uint8_t slot) {
    return update(owner, slot, nullptr, 0, true);
}

ProgramResult ProfilePrograms::update(const mission::ProfileInfo& owner, uint8_t slot,
                                      const uint8_t* bytes, size_t length, bool eraseSlot) {
    if (slot >= profiles::kProgramSlots) return ProgramResult::Rejected;
    profiles::ProfileState state;
    profiles::Child* child = nullptr;
    const auto status = open(owner, state, child);
    if (status != ProgramResult::Ok) return status;
    const auto current = child->programIds[slot];
    if (current > 2 || state.syncRevision == UINT64_MAX) return ProgramResult::RecoveryRequired;
    if (eraseSlot && !current) return ProgramResult::Empty;

    const uint8_t next = eraseSlot ? 0 : current == 1 ? 2 : 1;
    const auto committedRevision = ++state.syncRevision;
    child->programIds[slot] = next;
    ProgramWrite job{*this, fileKey(owner, slot, next), bytes, length};
    if (banks_.save(state, eraseSlot ? nullptr : stage, &job)) return ProgramResult::Ok;

    // The commit marker might have landed before a sync or readback reported failure.
    if (banks_.load(state) != LoadResult::Ready) return ProgramResult::RecoveryRequired;
    if (state.syncRevision != committedRevision) return ProgramResult::IoError;
    if (eraseSlot) return ProgramResult::Ok;
    ProgramInfo verified;
    const auto result = readCopy(owner, slot, next, verified);
    if (result != ProgramResult::Ok) return result;
    return verified.size == length && memcmp(bytes, scratch_, length) == 0
        ? ProgramResult::Ok : ProgramResult::RecoveryRequired;
}

bool FlashProgramFiles::read(const ProgramFileKey& key, uint8_t* bytes, size_t capacity, size_t& length) {
    length = 0;
    char path[256];
    if (!pathFor(path, root_, key)) return false;
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    length = fread(bytes, 1, capacity, file);
    const bool complete = fgetc(file) == EOF && !ferror(file);
    const bool closed = fclose(file) == 0;
    return complete && closed;
}

bool FlashProgramFiles::write(const ProgramFileKey& key, const uint8_t* bytes, size_t length) {
    char path[256];
    if (!pathFor(path, root_, key)) return false;
    FILE* file = fopen(path, "wb");
    if (!file) return false;
    const bool synced = fwrite(bytes, 1, length, file) == length &&
                        fflush(file) == 0 && fsync(fileno(file)) == 0;
    const bool closed = fclose(file) == 0;
    return synced && closed;
}

}  // namespace profile_storage
