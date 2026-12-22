#ifndef ADVENTURE2_H
#define ADVENTURE2_H

#include <type_traits>

#include "Mission2xCardMagic.h"

namespace mission
{
namespace adventure2
{
// Room for any one Adventure 2 mission (all six are Mission2xCardMagic).
using Storage = std::aligned_union_t<1, Mission2xCardMagic>;

// Builds the mission in `storage`. nullptr when the id is not an Adventure 2 mission.
Mission *create(MissionId id, void *storage);
} // namespace adventure2
} // namespace mission

#endif // ADVENTURE2_H
