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
    bool save(const profiles::ProfileState& state);
    bool reserveAttempts(uint64_t count, profiles::ProfileState& state,
                         missions::AttemptId& first);

private:
    bool writeBank(unsigned bank, uint64_t seq, const profiles::ProfileState& state);
    BankFiles& files_;
    LoadResult status_ = LoadResult::RecoveryRequired;
    unsigned activeBank_ = 0;
    uint64_t sequence_ = 0;
    missions::RobotId robotId_ = 0;
    missions::Generation generation_ = 0;
    missions::AttemptId reservedThrough_ = 0;
};

}  // namespace profile_storage
