#include "starlight/core/actions/SwapMaterialAction.hpp"

#include "core/logging/LoggingFactory.hpp"
#include "starlight/event/MaterialSwapCommitted.hpp"
#include "starlight/event/MaterialSwapRolledBack.hpp"
#include "starlight/structs/MaterialSwapCommitInfo.hpp"
#include "starlight/virtual/StarMaterial.hpp"

#include <star_common/EventBus.hpp>

#include <cassert>
#include <exception>
#include <span>
#include <utility>
#include <vulkan/vulkan.hpp>

namespace star::core::actions
{
SwapMaterialAction::SwapMaterialAction(command::material::MaterialTarget target, StarMaterial *material,
                                       StarShaderInfo::ShaderInfo newInfo, Handle newResource, FailureMode failureMode,
                                       common::EventBus &eventBus)
    : m_target(std::move(target)), m_material(material), m_newInfo(std::move(newInfo)),
      m_newResource(std::move(newResource)), m_failureMode(failureMode), m_eventBus(&eventBus)
{
    assert(m_material != nullptr && "SwapMaterialAction requires a validated material");
}

SwapMaterialAction SwapMaterialAction::Builder::build()
{
    assert(m_material != nullptr && "SwapMaterialAction::Builder requires a validated material; "
                                    "provide it with setMaterial()");
    assert(m_eventBus != nullptr && "SwapMaterialAction::Builder requires the event bus; "
                                    "provide it with setEventBus()");

    return SwapMaterialAction(std::move(m_target), m_material, std::move(m_newInfo), std::move(m_newResource),
                              m_failureMode, *m_eventBus);
}

void SwapMaterialAction::commit()
{
    assert(m_material != nullptr && "SwapMaterialAction was constructed without a validated material");

    m_material->setResourceHandle(m_target.setIndex, m_target.bindingIndex, std::move(m_newInfo),
                                  m_target.frameInFlightIndex);

    if (m_eventBus != nullptr)
    {
        // Retirement of the replaced resource is the registering service's business (from its own swap record);
        // the action only announces the new binding.
        const star::MaterialSwapCommitInfo infos{.material = m_target.material, .newResource = m_newResource};
        m_eventBus->emit(event::MaterialSwapCommitted{std::span<const star::MaterialSwapCommitInfo>{&infos, 1}});
    }
}

void SwapMaterialAction::rollback()
{
    if (m_eventBus != nullptr)
        m_eventBus->emit(event::MaterialSwapRolledBack{m_target.material});
}

void SwapMaterialAction::terminate()
{
    core::logging::error("SwapMaterialAction: material swap failed with a Terminate policy; aborting");
    std::terminate();
}

bool SwapMaterialAction::consult(condition::ConditionState conditionVerdict)
{
    // Failure dominates: the pre-unification resolve consulted failed verdicts before pending ones, so a failed
    // condition reverts the swap even while other conditions are still pending.
    if (conditionVerdict == condition::ConditionState::Failed)
    {
        if (getFailureMode() == FailureMode::Rollback)
            rollback();
        else
            terminate();

        return true;
    }

    if (conditionVerdict == condition::ConditionState::Pending)
        return false;

    commit();
    return true;
}
} // namespace star::core::actions
