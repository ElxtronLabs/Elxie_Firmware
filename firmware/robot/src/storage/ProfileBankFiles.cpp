#include "ProfileBankFiles.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>

namespace profile_storage {
namespace {

bool bankPath(char (&path)[256], const char* directory, unsigned bank) {
    if (bank > 1) return false;
    const int count = snprintf(path, sizeof path, "%s/bank%u.bin", directory, bank);
    return count > 0 && static_cast<size_t>(count) < sizeof path;
}

}  // namespace

bool ProfileBankFiles::prepareDirectory() const {
    if (mkdir(directory_, 0775) == 0) return true;
    struct stat directory;
    return errno == EEXIST && stat(directory_, &directory) == 0 && S_ISDIR(directory.st_mode);
}

BankRead ProfileBankFiles::read(unsigned bank, uint8_t* bytes, size_t capacity, size_t& length) {
    length = 0;
    char path[256];
    if (!bankPath(path, directory_, bank)) return BankRead::Error;
    FILE* file = fopen(path, "rb");
    if (!file) return errno == ENOENT ? BankRead::Missing : BankRead::Error;
    length = fread(bytes, 1, capacity, file);
    const bool complete = fgetc(file) == EOF && !ferror(file);
    const bool closed = fclose(file) == 0;
    return complete && closed ? BankRead::Present : BankRead::Error;
}

bool ProfileBankFiles::write(unsigned bank, size_t offset, const uint8_t* bytes, size_t length) {
    char path[256];
    if (!bankPath(path, directory_, bank) || offset > LONG_MAX) return false;
    FILE* file = fopen(path, "r+b");
    if (!file && errno == ENOENT && offset == 0) file = fopen(path, "wb");
    if (!file) return false;
    const bool synced = fseek(file, static_cast<long>(offset), SEEK_SET) == 0 &&
                        fwrite(bytes, 1, length, file) == length &&
                        fflush(file) == 0 && fsync(fileno(file)) == 0;
    const bool closed = fclose(file) == 0;
    return synced && closed;
}

}  // namespace profile_storage
