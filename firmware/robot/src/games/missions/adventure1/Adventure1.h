#ifndef ADVENTURE1_H
#define ADVENTURE1_H

#include <type_traits>

#include "Mission11ZoomZoom.h"
#include "Mission12GoStop.h"
#include "Mission13Park.h"
#include "Mission14Delivery.h"

namespace mission
{
namespace adventure1
{
// Room for any one Adventure 1 mission. Only one attempt runs at a time, so the runner keeps a
// single block (shared with the other adventures) instead of one object per mission.
using Storage = std::aligned_union_t<1, Mission11ZoomZoom, Mission12GoStop, Mission13Park, Mission14Delivery>;

// Builds the mission in `storage` (at least sizeof(Storage), suitably aligned). nullptr when the id
// is not an Adventure 1 mission that exists yet.
Mission *create(MissionId id, void *storage);
} // namespace adventure1
} // namespace mission

#endif // ADVENTURE1_H
