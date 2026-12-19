#pragma once

#include <stddef.h>
#include "../profiles/ProfileState.h"

namespace profile_storage {

enum class BankRead { Missing, Present, Error };

// Single caller outside the activity loop. Each write must sync and close.
struct BankFiles {
    virtual ~BankFiles() = default;
    virtual BankRead read(unsigned bank, uint8_t* bytes, size_t capacity, size_t& length) = 0;
    virtual bool write(unsigned bank, size_t offset, const uint8_t* bytes, size_t length) = 0;
};

enum class LoadResult { Empty, Ready, RecoveryRequired };

class ProfileBanks {
public:
    explicit ProfileBanks(BankFiles& files) : files_(files) {}
    LoadResult load(profiles::ProfileState& out);
    // Call only as part of verified provisioning of the profile store.
    bool initialize(const profiles::ProfileState& state);
    // Optional blob staging runs after the inactive bank is invalidated and
    // before the new metadata is written. It must run on the same storage worker.
    using Prepare = bool (*)(void*);
    bool save(const profiles::ProfileState& state, Prepare prepare = nullptr, void* context = nullptr);
    bool reserveAttempts(uint64_t count, profiles::ProfileState& state,
                         uint32_t& first);

private:
    bool writeBank(unsigned bank, uint64_t seq, const profiles::ProfileState& state,
                   Prepare prepare = nullptr, void* context = nullptr);
    BankFiles& files_;
    LoadResult status_ = LoadResult::RecoveryRequired;
    unsigned activeBank_ = 0;
    uint64_t sequence_ = 0;
    uint32_t robotId_ = 0;
    uint32_t generation_ = 0;
    uint32_t reservedThrough_ = 0;
    uint64_t syncRevision_ = 0;
    uint64_t cloudAckRevision_ = 0;
};

}  // namespace profile_storage
