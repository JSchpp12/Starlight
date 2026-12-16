#include "starlight/core/condition/RegisterTransferWait.hpp"

#include "core/device/managers/Buffer.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/device/managers/Image.hpp"
#include "starlight/command/command_order/ForceCPURecordingWait.hpp"
#include "starlight/core/condition/GpuTimelineWait.hpp"
#include "starlight/core/condition/ReadinessCondition.hpp"
#include "starlight/core/device/DeviceContext.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"

#include <star_common/Handle.hpp>

#include <utility>

namespace star::core::condition
{
bool RegisterTransferWait(core::device::DeviceContext &context, Handle pass, Handle resource, Handle semaphoreRecord,
                          vk::PipelineStageFlags stages, ConditionFailureMode failureMode) noexcept
{
    if (!pass.isInitialized() || !resource.isInitialized() || !semaphoreRecord.isInitialized())
        return false;

    const GpuTimelineWait gpuWait{.semaphoreRecord = semaphoreRecord, .stages = stages};
    auto &passRecord = context.getManagerCommandBuffer().m_manager.get(pass);
    if (!passRecord.setGPUWaitConditionsOneTime(std::span<const GpuTimelineWait>{&gpuWait, 1}))
        return false;

    // Frame-wide transfer waits are drained by ManagerCommandBuffer immediately before the finalization phase
    // records; an unset pass marks this wait for that container.
    star::command_order::ForceCPURecordingWait command{};
    command.setFailureMode(failureMode);
    command.addResource(resource);
    context.getCmdBus().submit(command);
    return true;
}

ReadinessCondition MakeTransferReadinessCondition(core::device::DeviceContext &context, const setup::TransferWait &wait)
{
    auto &managers = context.getGraphicsManagers();

    if (wait.key.getType() == managers.imageManager.getHandleType())
        return ReadinessCondition{wait.key, ImageReadiness{&managers.imageManager}};
    if (wait.key.getType() == managers.bufferManager.getHandleType())
        return ReadinessCondition{wait.key, BufferReadiness{&managers.bufferManager}};
    return ReadinessCondition{wait.key, RenderResourceBufferReadiness{context.getDeviceID()}};
}
} // namespace star::core::condition
