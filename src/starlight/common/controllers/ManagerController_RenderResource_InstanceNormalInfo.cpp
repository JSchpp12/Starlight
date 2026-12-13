#include "ManagerController_RenderResource_InstanceNormalInfo.hpp"

#include "TransferRequest_InstanceNormalInfo.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/helper/queue/QueueHelpers.hpp"

void star::ManagerController::RenderResource::InstanceNormalInfo::setForUpdate()
{
    for (size_t i = 0; i < m_needsUpdatedThisFrame.size(); i++)
    {
        m_needsUpdatedThisFrame[i] = true;
    }
}

void star::ManagerController::RenderResource::InstanceNormalInfo::prepRender(core::device::DeviceContext &context,
                                                                             uint8_t numFramesInFlight)
{
    m_needsUpdatedThisFrame.resize(numFramesInFlight, true);

    Buffer::prepRender(context, numFramesInFlight);
}

std::unique_ptr<star::TransferRequest::Buffer> star::ManagerController::RenderResource::InstanceNormalInfo::
    createTransferRequest(star::core::device::DeviceContext &context, uint8_t frameInFlightIndex)
{
    assert(m_instances && "Instances must be provided before use");

    m_needsUpdatedThisFrame[frameInFlightIndex] = false;

    return std::make_unique<star::TransferRequest::InstanceNormalInfo>(
        *m_instances,
        core::helper::GetEngineDefaultQueue(context.getEventBus(), context.getGraphicsManagers().queueManager,
                                            star::Queue_Type::Tgraphics)
            ->getParentQueueFamilyIndex(),
        context.getDevice().getPhysicalDevice().getProperties().limits.minUniformBufferOffsetAlignment);
}

bool star::ManagerController::RenderResource::InstanceNormalInfo::doesFrameInFlightDataNeedUpdated(
    const common::FrameTracker &frameTracker) const
{
    const size_t frameInFlightIndex = static_cast<size_t>(frameTracker.getCurrent().getFrameInFlightIndex());

    return m_needsUpdatedThisFrame[frameInFlightIndex];
}
