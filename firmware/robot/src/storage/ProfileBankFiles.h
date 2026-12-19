#pragma once

#include "ProfileBanks.h"

namespace profile_storage {

// Directory must already exist on a mounted volume. The path must outlive this object.
class ProfileBankFiles final : public BankFiles {
public:
    explicit ProfileBankFiles(const char* directory = "/ffat/profiles") : directory_(directory) {}
    bool prepareDirectory() const;
    BankRead read(unsigned bank, uint8_t* bytes, size_t capacity, size_t& length) override;
    bool write(unsigned bank, size_t offset, const uint8_t* bytes, size_t length) override;

private:
    const char* directory_;
};

}  // namespace profile_storage
