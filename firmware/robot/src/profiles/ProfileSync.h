#pragma once

#include "ProfileState.h"

namespace profiles {

struct SyncCursor {
    uint32_t robotId = 0;
    uint32_t generation = 0;
    uint64_t revision = 0;
};

enum class SyncRead {
    Ok,
    SnapshotRequired,
    GenerationChanged,
    InvalidCursor,
    Unavailable
};

struct MissionChanges {
    // The cursor the consumer may persist after applying this entire batch.
    SyncCursor through{};
    uint8_t count = 0;
    MissionReceipt entries[kMissionJournalCapacity]{};
};

struct SyncedChild {
    uint32_t profileId = 0;
    mission::ProgressView progress{};
    uint32_t evidence[mission::MISSION_COUNT]{};
    uint8_t petScore = 0;
    uint32_t rewards = 0;
    // Slot occupancy only. Program content uses the authorized program service.
    uint8_t occupiedPrograms = 0;
};

struct SyncSnapshot {
    SyncCursor cursor{};
    uint32_t activeProfileId = 0;
    uint8_t childCount = 0;
    SyncedChild children[kChildSlots]{};
    uint8_t recentMissionCount = 0;
    MissionReceipt recentMissions[kMissionJournalCapacity]{};
};

}  // namespace profiles
