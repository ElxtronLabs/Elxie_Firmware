#include "storage.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <errno.h>
#include <unistd.h>

#include "../storage/FlashVolume.h"

#include "platform.h"
#include "vm/opcodes_gen.h"

static const char* TAG = "storage";
// Programs live on the FAT partition of app3M_fat9M_16MB (mounted at /ffat by FFat).
static const char* BASE = "/ffat";

namespace storage {

static void fullPath(const char* path, char* out, size_t n) { snprintf(out, n, "%s/blocks%s", BASE, path); }
static void slotPath(uint8_t slot, char* out, size_t n) { snprintf(out, n, "%s/blocks/slot%u.elxb", BASE, slot); }
static bool exists(const char* full) {
  struct stat st;
  return stat(full, &st) == 0;
}

// A reset between the two renames leaves the previous file under .bak.
static FILE* openSaved(const char* full) {
  FILE* file = fopen(full, "rb");
  if (file || errno != ENOENT) return file;
  char backup[72];
  snprintf(backup, sizeof backup, "%s.bak", full);
  return fopen(backup, "rb");
}

bool begin() {
  if (!flash_storage::mount()) {
    BLK_LOG(TAG, "FFat mount failed. Check provisioning or recover the volume.");
    return false;
  }
  if (mkdir("/ffat/blocks", 0775) == 0) return true;
  struct stat directory;
  return errno == EEXIST && stat("/ffat/blocks", &directory) == 0 && S_ISDIR(directory.st_mode);
}

bool saveBlob(const char* path, const void* data, size_t len) {
  char full[64], tmp[72], backup[72];
  fullPath(path, full, sizeof full);
  snprintf(tmp, sizeof tmp, "%s.tmp", full);
  snprintf(backup, sizeof backup, "%s.bak", full);
  FILE* file = fopen(tmp, "wb");
  if (!file) return false;
  bool ready = fwrite(data, 1, len, file) == len &&
               fflush(file) == 0 && fsync(fileno(file)) == 0;
  if (fclose(file) != 0) ready = false;
  if (ready && exists(full)) {
    // FAT may reject rename onto an existing destination.
    ready = (remove(backup) == 0 || errno == ENOENT) && rename(full, backup) == 0;
  }
  if (ready && rename(tmp, full) == 0) return true;
  remove(tmp);
  return false;
}

bool loadBlob(const char* path, void* data, size_t len) {
  char full[64];
  fullPath(path, full, sizeof full);
  FILE* f = openSaved(full);
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  bool ok = size == (long)len && fread(data, 1, len, f) == len;
  fclose(f);
  return ok;
}

bool saveSlot(uint8_t slot, const uint8_t* data, size_t len) {
  if (slot >= elx::LIMIT_NUM_SLOTS) return false;
  char p[16];
  snprintf(p, sizeof p, "/slot%u.elxb", slot);
  return saveBlob(p, data, len);
}

size_t loadSlot(uint8_t slot, uint8_t* buf, size_t cap) {
  if (slot >= elx::LIMIT_NUM_SLOTS) return 0;
  char p[64];
  slotPath(slot, p, sizeof p);
  FILE* f = openSaved(p);
  if (!f) return 0;
  size_t n = fread(buf, 1, cap, f);
  bool more = fgetc(f) != EOF;  // file larger than the buffer: reject
  fclose(f);
  return more ? 0 : n;
}

bool deleteSlot(uint8_t slot) {
  if (slot >= elx::LIMIT_NUM_SLOTS) return false;
  char p[64], backup[72];
  slotPath(slot, p, sizeof p);
  snprintf(backup, sizeof backup, "%s.bak", p);
  const bool hadBackup = remove(backup) == 0;
  if (!hadBackup && errno != ENOENT) return false;
  return remove(p) == 0 || (errno == ENOENT && hadBackup);
}

SlotInfo slotInfo(uint8_t slot) {
  SlotInfo info{};
  if (slot >= elx::LIMIT_NUM_SLOTS) return info;
  char p[64];
  slotPath(slot, p, sizeof p);
  FILE* f = openSaved(p);
  if (!f) return info;
  struct stat st;
  if (fstat(fileno(f), &st) != 0) {
    fclose(f);
    return info;
  }
  info.used = true;
  info.size = (uint16_t)st.st_size;
  uint8_t hdr[28];
  if (fread(hdr, 1, sizeof hdr, f) == sizeof hdr) {
    memcpy(info.name, hdr + 12, 16);
    info.name[16] = 0;
  }
  fclose(f);
  return info;
}

}  // namespace storage
