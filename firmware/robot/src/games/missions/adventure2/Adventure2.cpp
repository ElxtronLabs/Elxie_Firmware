#include "Adventure2.h"

#include <new>

namespace mission
{
namespace adventure2
{
Mission *create(MissionId id, void *storage)
{
    const uint8_t n = (uint8_t)id;
    if (n < (uint8_t)MissionId::M2_1 || n > (uint8_t)MissionId::M2_6)
        return nullptr;
    return new (storage) Mission2xCardMagic(id);
}
} // namespace adventure2
} // namespace mission
