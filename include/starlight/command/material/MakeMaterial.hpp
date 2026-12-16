#pragma once

#include <starlight/core/condition/ReadinessCondition.hpp>
#include <starlight/setup/RenderResourceSetup.hpp>
#include <starlight/virtual/StarMaterial.hpp>

#include <star_common/Handle.hpp>
#include <star_common/IServiceCommandWithReply.hpp>

#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace star::command::material
{
namespace make_material
{
inline constexpr const char *GetTypeName()
{
    return "ScMatM";
}
} // namespace make_material

/// @brief Create a material at prepRender and apply its waits/prep directly to the owning pass.
struct MakeMaterial : public star::common::IServiceCommandWithReply<Handle>
{
    static inline constexpr std::string_view GetUniqueTypeName()
    {
        return make_material::GetTypeName();
    }

    MakeMaterial(std::unique_ptr<StarMaterial> material, std::vector<setup::TransferWait> waits,
                 setup::RenderResourceSetup::PrepRequest prep, Handle commandBuffer,
                 star::core::condition::ReadinessCondition conditions = {})
        : material(std::move(material)), waits(std::move(waits)), prep(std::move(prep)),
          commandBuffer(std::move(commandBuffer)), conditions(std::move(conditions))
    {
    }

    std::unique_ptr<StarMaterial> material;
    std::vector<setup::TransferWait> waits;
    setup::RenderResourceSetup::PrepRequest prep;
    /// @brief Command buffer of the pass that records this material.
    Handle commandBuffer;
    /// @brief Readiness conditions the service must satisfy before committing the material resource.
    star::core::condition::ReadinessCondition conditions;
};
} // namespace star::command::material
