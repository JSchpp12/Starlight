#include "starlight/core/condition/ReadinessCondition.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/device/managers/Buffer.hpp"
#include "core/device/managers/Image.hpp"
#include "core/device/managers/Pipeline.hpp"
#include "core/device/managers/Shader.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "managers/ManagerRenderResource.hpp"
#include "starlight/core/helper/readiness_condition/ReadinessConditionHelpers.hpp"

#include <chrono>
#include <thread>
#include <type_traits>
#include <utility>

namespace star::core::condition
{

static void WaitForProbe(const Handle &resource, const ReadinessVariant &readiness)
{
    std::visit(
        [&resource](const auto &probe) {
            using Probe = std::decay_t<decltype(probe)>;
            if constexpr (std::is_same_v<Probe, ImageReadiness>)
            {
                if (probe.manager != nullptr)
                    probe.manager->waitForReady(resource);
            }
            else if constexpr (std::is_same_v<Probe, BufferReadiness>)
            {
                if (probe.manager != nullptr)
                    probe.manager->waitForReady(resource);
            }
            else if constexpr (std::is_same_v<Probe, RenderResourceBufferReadiness>)
            {
                if (probe.deviceID.isInitialized())
                    ManagerRenderResource::waitForReady(probe.deviceID, resource);
            }
            else if constexpr (std::is_same_v<Probe, ShaderReadiness>)
            {
                if (probe.manager != nullptr)
                    probe.manager->waitForReady(resource);
            }
            else
            {
                // Pipeline builds are queued from the main-thread completion path.
                if (probe.manager == nullptr || probe.context == nullptr)
                    return;

                // Check complete while waiting instead of calling Pipeline::waitForReady(), which would wait on a
                // future that may never be queued.
                for (;;)
                {
                    probe.context->manualTriggerOfCheckForMessages();
                    if (probe.check(resource) != ConditionState::Pending)
                        return;
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                }
            }
        },
        readiness);
}

ConditionState ImageReadiness::check(const Handle &resource) const
{
    if (manager == nullptr)
        return ConditionState::Failed;

    if (manager->isReady(resource))
        return ConditionState::Ready;
    return manager->isPending(resource) ? ConditionState::Pending : ConditionState::Failed;
}

ConditionState BufferReadiness::check(const Handle &resource) const
{
    if (manager == nullptr)
        return ConditionState::Failed;

    if (manager->isReady(resource))
        return ConditionState::Ready;
    return manager->isPending(resource) ? ConditionState::Pending : ConditionState::Failed;
}

ConditionState RenderResourceBufferReadiness::check(const Handle &resource) const
{
    if (!deviceID.isInitialized())
        return ConditionState::Failed;

    if (ManagerRenderResource::isReady(deviceID, resource))
        return ConditionState::Ready;
    return ManagerRenderResource::isPending(deviceID, resource) ? ConditionState::Pending : ConditionState::Failed;
}

ConditionState ShaderReadiness::check(const Handle &resource) const
{
    if (manager == nullptr)
        return ConditionState::Failed;

    if (manager->isReady(resource))
        return ConditionState::Ready;
    if (manager->isPending(resource))
        return ConditionState::Pending;

    // Shader records are created synchronously, so the slot is not pending while the compile future is.
    const auto *record = manager->get(resource);
    if (record == nullptr)
        return ConditionState::Failed;
    return record->compiled.has_value() ? ConditionState::Pending : ConditionState::Failed;
}

ConditionState PipelineReadiness::check(const Handle &resource) const
{
    if (manager == nullptr || !resource.isInitialized())
        return ConditionState::Failed;

    // Cheap path: Manager::isReady resolves a ready record-level future. Avoid draining the complete-message queue
    // while already built.
    if (manager->isReady(resource))
        return ConditionState::Ready;

    // A pending pipeline build is queued from the main-thread completion path. Without a context to pump those
    // completions the condition can never resolve, so treat it as failed instead of waiting forever.
    if (context == nullptr)
        return ConditionState::Failed;

    context->manualTriggerOfCheckForMessages();

    const auto *record = manager->get(resource);
    if (record == nullptr)
        return ConditionState::Failed;

    if (record->isReady())
        return ConditionState::Ready;

    // A still-engaged future means the build has not published yet; no future and no pipeline means it failed.
    return record->pending.has_value() ? ConditionState::Pending : ConditionState::Failed;
}

ConditionState CheckReadiness(const Handle &resource, const ReadinessVariant &readiness)
{
    return std::visit([&resource](const auto &probe) { return probe.check(resource); }, readiness);
}

ReadinessCondition::ReadinessCondition(Handle owner, ReadinessVariant readiness)
{
    add(std::move(owner), std::move(readiness));
}

void ReadinessCondition::add(Handle owner, ReadinessVariant readiness)
{
    m_readinessByOwner.insert_or_assign(std::move(owner), std::move(readiness));
}

ConditionState ReadinessCondition::evaluate(ConditionStateReport &report)
{
    bool failed = false;
    bool pending = false;

    for (auto it = m_readinessByOwner.begin(); it != m_readinessByOwner.end();)
    {
        const auto current = it++;
        const ConditionState state = TryCheckReadiness(current->first, current->second);

        if (state == ConditionState::Failed)
        {
            failed = true;
            report.addFailed(current->first);
            m_readinessByOwner.erase(current);
        }
        else if (state == ConditionState::Pending)
        {
            pending = true;
            ++report.pendingCount;
        }
        else
        {
            m_readinessByOwner.erase(current);
        }
    }

    if (failed)
        return ConditionState::Failed;
    return pending ? ConditionState::Pending : ConditionState::Ready;
}

ConditionState ReadinessCondition::check(const Handle &owner) const
{
    const auto it = m_readinessByOwner.find(owner);
    if (it == m_readinessByOwner.end())
        return ConditionState::Failed;

    return TryCheckReadiness(it->first, it->second);
}

ConditionState ReadinessCondition::check() const
{
    bool pending = false;
    for (const auto &[owner, readiness] : m_readinessByOwner)
    {
        const ConditionState state = TryCheckReadiness(owner, readiness);

        if (state == ConditionState::Failed)
            return ConditionState::Failed;
        if (state == ConditionState::Pending)
            pending = true;
    }

    return pending ? ConditionState::Pending : ConditionState::Ready;
}

void ReadinessCondition::waitForReady()
{
    for (const auto &[owner, readiness] : m_readinessByOwner)
    {
        if (TryCheckReadiness(owner, readiness) == ConditionState::Pending)
            WaitForProbe(owner, readiness);
    }
}

ConditionState EvaluateReadiness(const ReadinessCondition &condition, std::chrono::steady_clock::time_point deadline)
{
    while (true)
    {
        const ConditionState state = condition.check();
        if (state == ConditionState::Failed)
            return ConditionState::Failed;
        if (state == ConditionState::Ready)
            return ConditionState::Ready;

        if (std::chrono::steady_clock::now() >= deadline)
            return ConditionState::Pending;

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool WaitForReadiness(const ReadinessCondition &condition, std::chrono::milliseconds timeout)
{
    const ConditionState state = EvaluateReadiness(condition, std::chrono::steady_clock::now() + timeout);
    if (state == ConditionState::Ready)
        return true;

    core::logging::warning("Readiness wait did not complete for ", condition.count(),
                           " condition(s); state=", state == ConditionState::Failed ? "failed" : "pending");
    return false;
}
} // namespace star::core::condition
