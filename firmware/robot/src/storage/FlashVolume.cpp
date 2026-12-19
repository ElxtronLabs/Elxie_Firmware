#include "FlashVolume.h"

#include <FFat.h>
#include <esp_partition.h>

namespace {
constexpr char kMountPath[] = "/ffat";
constexpr char kPartition[] = "ffat";
constexpr uint8_t kOpenFiles = 10;
}

bool flash_storage::mount() {
    return FFat.begin(false, kMountPath, kOpenFiles, kPartition);
}

bool flash_storage::provisionErasedVolume() {
    const auto* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, kPartition);
    if (!partition) return false;
    uint8_t buffer[512];
    for (size_t offset = 0; offset < partition->size; offset += sizeof buffer) {
        const size_t remaining = partition->size - offset;
        const size_t count = remaining < sizeof buffer ? remaining : sizeof buffer;
        if (esp_partition_read_raw(partition, offset, buffer, count) != ESP_OK) return false;
        for (size_t i = 0; i < count; ++i)
            if (buffer[i] != 0xff) return false;
    }
    return FFat.begin(true, kMountPath, kOpenFiles, kPartition);
}
