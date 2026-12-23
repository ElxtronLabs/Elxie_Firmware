#ifndef ADVENTURE3_H
#define ADVENTURE3_H

#include <type_traits>

#include "Mission31Peekaboo.h"
#include "Mission32Freeze.h"
#include "Mission3xRules.h"

namespace mission
{
namespace adventure3
{
// Room for any one Adventure 3 mission (3.3-3.5 are one class, Mission3xRules).
using Storage = std::aligned_union_t<1, Mission31Peekaboo, Mission32Freeze, Mission3xRules>;

// Builds the mission in `storage`. nullptr when the id is not an Adventure 3 mission.
Mission *create(MissionId id, void *storage);
} // namespace adventure3
} // namespace mission

#endif // ADVENTURE3_H
