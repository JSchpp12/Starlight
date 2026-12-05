#include "ManagerController_RenderResource_LightList.hpp"

#include "TransferRequest_LightList.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/helper/queue/QueueHelpers.hpp"

#include <star_common/helper/CastHelpers.hpp>

std::unique_ptr<star::TransferRequest::Buffer> star::ManagerController::RenderResource::LightList::
    createTransferRequest(core::device::DeviceContext &context, uint8_t frameInFlightIndex)
{
    storeLightCount(frameInFlightIndex);

    return std::make_unique<TransferRequest::LightList>(
        *m_lights, core::helper::GetEngineDefaultQueue(
                       context.getEventBus(), context.getGraphicsManagers().queueManager, star::Queue_Type::Tgraphics)
                       ->getParentQueueFamilyIndex());
}

bool star::ManagerController::RenderResource::LightList::doesFrameInFlightDataNeedUpdated(
    const common::FrameTracker &frameTracker) const
{
    return true;
    const size_t frameInFlightIndex = static_cast<size_t>(frameTracker.getCurrent().getFrameInFlightIndex());

    assert(frameInFlightIndex < m_lastWriteNumLights.size());

    return m_lastWriteNumLights[frameInFlightIndex] != m_lights->size();
}

void star::ManagerController::RenderResource::LightList::storeLightCount(uint8_t frameInFlightIndex)
{
    assert(frameInFlightIndex < m_lastWriteNumLights.size());

    uint16_t numLights = 0;
    star::common::casts::SafeCast<size_t, uint16_t>(m_lights->size(), numLights);

    m_lastWriteNumLights[frameInFlightIndex] = std::move(numLights);
}