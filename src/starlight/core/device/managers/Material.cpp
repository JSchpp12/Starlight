#include "device/managers/Material.hpp"

#include "virtual/StarMaterial.hpp"

namespace star::core::device::manager
{
void MaterialRecord::cleanupRender(device::StarDevice &device)
{
    (void)device;
}

Material::Material() : Base(GetMaterialEventTypeName)
{
}

MaterialRecord Material::createRecord(MaterialRequest &&request) const
{
    return MaterialRecord{std::move(request.material)};
}
} // namespace star::core::device::manager
