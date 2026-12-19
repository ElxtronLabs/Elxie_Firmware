#include "Adventure1.h"

#include <new>

namespace mission
{
namespace adventure1
{
Mission *create(MissionId id, void *storage)
{
    switch (id)
    {
    case MissionId::M1_1: return new (storage) Mission11ZoomZoom();
    case MissionId::M1_2: return new (storage) Mission12GoStop();
    case MissionId::M1_3: return new (storage) Mission13Park();
    case MissionId::M1_4: return new (storage) Mission14Delivery();
    default: return nullptr;
    }
}
} // namespace adventure1
} // namespace mission
