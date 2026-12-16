#pragma once

#include "starlight/command/material/SetMaterialResource.hpp"
#include "starlight/core/condition/Condition.hpp"
#include "starlight/wrappers/graphics/StarShaderInfo.hpp"

#include <star_common/Handle.hpp>

#include <utility>

namespace star
{
class StarMaterial;

namespace common
{
class EventBus;
}
} // namespace star

namespace star::core::actions
{
/// @brief The reaction a material swap performs when its owning pass's CPU recording conditions resolve on it
class SwapMaterialAction
{
  public:
    enum class FailureMode
    {
        /// @brief Abandon the one-shot definition, retire the new resource, and notify the app.
        Rollback,
        /// @brief The readiness of a committed-for draw failed terminally; abort the process.
        Terminate
    };

    /// @brief Assembles every value the swap needs, resolved before the action exists; no lookups at reaction time.
    class Builder
    {
      public:
        Builder() = default;

        Builder &setTarget(command::material::MaterialTarget target)
        {
            m_target = std::move(target);
            return *this;
        }

        Builder &setMaterial(StarMaterial *material)
        {
            m_material = material;
            return *this;
        }

        /// @brief The prepared binding for the new resource, ready to hand to StarMaterial::setResourceHandle.
        Builder &setNewInfo(StarShaderInfo::ShaderInfo newInfo)
        {
            m_newInfo = std::move(newInfo);
            return *this;
        }

        Builder &setNewResource(Handle newResource)
        {
            m_newResource = std::move(newResource);
            return *this;
        }

        Builder &setFailureMode(FailureMode failureMode)
        {
            m_failureMode = failureMode;
            return *this;
        }

        Builder &setEventBus(common::EventBus &eventBus)
        {
            m_eventBus = &eventBus;
            return *this;
        }

        SwapMaterialAction build();

      private:
        command::material::MaterialTarget m_target;
        StarMaterial *m_material{nullptr};
        StarShaderInfo::ShaderInfo m_newInfo;
        Handle m_newResource;
        FailureMode m_failureMode{FailureMode::Terminate};
        common::EventBus *m_eventBus{nullptr};
    };

    /// @brief Bind the new resource and announce the commit; retirement and the rollback abandon happen
    /// service-side, from the service's own swap record.
    void commit();
    /// @brief Announce the rollback; the service abandons the definition and retires the rejected resource.
    void rollback();
    /// @brief A committed-for draw's readiness failed terminally; log and abort.
    void terminate();

    /// @brief React to the verdict of this action's registered conditions.
    /// @returns whether the action is terminal and may be dropped.
    bool consult(condition::ConditionState conditionVerdict);

    /// @brief How this swap reacts to a failed readiness verdict; consulted by the owning wait container.
    [[nodiscard]] FailureMode getFailureMode() const noexcept
    {
        return m_failureMode;
    }

  private:
    SwapMaterialAction(command::material::MaterialTarget target, StarMaterial *material,
                       StarShaderInfo::ShaderInfo newInfo, Handle newResource, FailureMode failureMode,
                       common::EventBus &eventBus);

    command::material::MaterialTarget m_target;
    StarMaterial *m_material;
    StarShaderInfo::ShaderInfo m_newInfo;
    Handle m_newResource;
    FailureMode m_failureMode{FailureMode::Terminate};
    common::EventBus *m_eventBus;
};
} // namespace star::core::actions
