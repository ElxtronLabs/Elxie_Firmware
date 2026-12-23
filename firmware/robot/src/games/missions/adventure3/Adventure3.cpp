#include "Adventure3.h"

#include <new>

namespace mission
{
namespace adventure3
{
Mission *create(MissionId id, void *storage)
{
    switch (id)
    {
    case MissionId::M3_1: return new (storage) Mission31Peekaboo();
    case MissionId::M3_2: return new (storage) Mission32Freeze();
    case MissionId::M3_3:
    case MissionId::M3_4:
    case MissionId::M3_5: return new (storage) Mission3xRules(id);
    default: return nullptr;
    }
}
} // namespace adventure3
} // namespace mission
