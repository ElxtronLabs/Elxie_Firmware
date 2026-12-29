#include "Adventure4.h"

#include <new>

namespace mission
{
namespace adventure4
{
Mission *create(MissionId id, void *storage)
{
    switch (id)
    {
    case MissionId::M4_1:
    case MissionId::M4_2:
    case MissionId::M4_3:
    case MissionId::M4_4:
    case MissionId::M4_5:
    case MissionId::M4_6:
    case MissionId::M4_7: return new (storage) Mission4xRoad(id);
    default: return nullptr;
    }
}
} // namespace adventure4
} // namespace mission
