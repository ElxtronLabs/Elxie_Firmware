#pragma once

#include "ProfileBanks.h"
#include "../blocks/vm/program.h"

namespace profile_storage {

struct ProgramFileKey {
    uint32_t robotId;
    uint32_t generation;
    uint32_t profileId;
    uint8_t slot;
    uint8_t copy;
};

struct ProgramFiles {
    virtual ~ProgramFiles() = default;
    // Never write more than capacity, and reject oversized or incomplete reads.
    virtual bool read(const ProgramFileKey& key, uint8_t* bytes, size_t capacity, size_t& length) = 0;
    virtual bool write(const ProgramFileKey& key, const uint8_t* bytes, size_t length) = 0;
};

enum class ProgramResult { Ok, Empty, Rejected, IoError, RecoveryRequired };

struct ProgramInfo {
    size_t size = 0;
    char name[17]{};
};

// Call only on the single storage worker that owns ProfileBanks. The activity
// manager supplies an authorized profile and prevents switches during the job.
class ProfilePrograms {
public:
    ProfilePrograms(ProfileBanks& banks, ProgramFiles& files,
                    elx::SupportFn syscalls, elx::SupportFn events)
        : banks_(banks), files_(files), syscalls_(syscalls), events_(events) {}

    ProgramResult list(const mission::ProfileInfo& owner, ProgramInfo (&out)[profiles::kProgramSlots]);
    ProgramResult load(const mission::ProfileInfo& owner, uint8_t slot, uint8_t* out,
                       size_t capacity, size_t& length);
    ProgramResult save(const mission::ProfileInfo& owner, uint8_t slot, const uint8_t* bytes, size_t length);
    ProgramResult erase(const mission::ProfileInfo& owner, uint8_t slot);

private:
    struct ProgramWrite {
        ProfilePrograms& store;
        ProgramFileKey key;
        const uint8_t* bytes;
        size_t length;
    };

    ProgramResult open(const mission::ProfileInfo& owner, profiles::ProfileState& state,
                       profiles::Child*& child);
    ProgramResult readCopy(const mission::ProfileInfo& owner, uint8_t slot, uint64_t copy,
                           ProgramInfo& info);
    ProgramResult update(const mission::ProfileInfo& owner, uint8_t slot, const uint8_t* bytes,
                         size_t length, bool erase);
    static bool stage(void* context);

    ProfileBanks& banks_;
    ProgramFiles& files_;
    elx::SupportFn syscalls_;
    elx::SupportFn events_;
    uint8_t scratch_[elx::LIMIT_MAX_PROGRAM_BYTES]{};
};

// Files are separate from legacy Blocks slots. The root must exist and outlive this object.
class FlashProgramFiles final : public ProgramFiles {
public:
    explicit FlashProgramFiles(const char* root = "/ffat/profiles") : root_(root) {}
    bool read(const ProgramFileKey& key, uint8_t* bytes, size_t capacity, size_t& length) override;
    bool write(const ProgramFileKey& key, const uint8_t* bytes, size_t length) override;

private:
    const char* root_;
};

}  // namespace profile_storage
