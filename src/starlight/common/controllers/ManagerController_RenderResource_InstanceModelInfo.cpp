#include "ManagerController_RenderResource_InstanceModelInfo.hpp"

#include "TransferRequest_InstanceModelInfo.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/helper/queue/QueueHelpers.hpp"

#include <cassert>

star::ManagerController::RenderResource::InstanceModelInfo::InstanceModelInfo(std::vector<StarEntity> *instances)
    : m_instances(std::move(instances))
{
    assert(m_instances && "Instances must be provided before use");
}

void star::ManagerController::RenderResource::InstanceModelInfo::prepRender(core::device::DeviceContext &context,
                                                                            uint8_t numFramesInFlight)
{
    m_needsUpdatedThisFrame.resize(numFramesInFlight, true);

    Buffer::prepRender(context, numFramesInFlight);
}

void star::ManagerController::RenderResource::InstanceModelInfo::setToUpdate()
{
    for (size_t i = 0; i < m_needsUpdatedThisFrame.size(); i++)
    {
        m_needsUpdatedThisFrame[i] = true;
    }
}

std::unique_ptr<star::TransferRequest::Buffer> star::ManagerController::RenderResource::InstanceModelInfo::
    createTransferRequest(star::core::device::DeviceContext &context, uint8_t frameInFlightIndex)
{
    m_needsUpdatedThisFrame[frameInFlightIndex] = false;

    return std::make_unique<TransferRequest::InstanceModelInfo>(
        *m_instances,
        core::helper::GetEngineDefaultQueue(context.getEventBus(), context.getGraphicsManagers().queueManager,
                                            star::Queue_Type::Tgraphics)
            ->getParentQueueFamilyIndex(),
        context.getDevice().getPhysicalDevice().getProperties().limits.minUniformBufferOffsetAlignment);
}

bool star::ManagerController::RenderResource::InstanceModelInfo::doesFrameInFlightDataNeedUpdated(
    const common::FrameTracker &frameTracker) const
{
    const size_t frameInFlightIndex = static_cast<size_t>(frameTracker.getCurrent().getFrameInFlightIndex());

    assert(frameInFlightIndex < m_needsUpdatedThisFrame.size());

    return m_needsUpdatedThisFrame[frameInFlightIndex];
}
