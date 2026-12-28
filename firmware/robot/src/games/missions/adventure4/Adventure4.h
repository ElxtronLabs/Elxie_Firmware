#ifndef ADVENTURE4_H
#define ADVENTURE4_H

#include <type_traits>

#include "Mission4xRoad.h"

namespace mission
{
namespace adventure4
{
// Room for any one Adventure 4 mission (4.1-4.7 are one class, Mission4xRoad).
using Storage = std::aligned_union_t<1, Mission4xRoad>;

// Builds the mission in `storage`. nullptr when the id is not an Adventure 4 mission.
Mission *create(MissionId id, void *storage);
} // namespace adventure4
} // namespace mission

#endif // ADVENTURE4_H
