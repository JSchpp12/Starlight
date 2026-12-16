#include "starlight/event/MaterialSwapRolledBack.hpp"

#include <star_common/HandleTypeRegistry.hpp>

namespace star::event
{
MaterialSwapRolledBack::MaterialSwapRolledBack(const Handle &material)
    : common::IEvent(common::HandleTypeRegistry::instance().registerType(GetUniqueTypeName())), m_material(material)
{
}
} // namespace star::event
