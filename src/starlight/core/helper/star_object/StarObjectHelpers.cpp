#include "starlight/core/helper/star_object/StarObjectHelpers.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "starlight/core/condition/RegisterTransferWait.hpp"
#include "starlight/virtual/ManagerController_RenderResource_Buffer.hpp"

namespace star::core
{
bool SubmitAndRegisterInstanceTransferWait(core::device::DeviceContext &context, uint8_t frameInFlightIndex,
                                           const Handle &targetCommandBuffer,
                                           const graphics::SemaphoreSyncPoint &transferRequestSyncInfo,
                                           ManagerController::RenderResource::Buffer &controller, const char *label)
{
    const auto [submitted, semaphoreRecord] =
        controller.submitUpdateIfNeeded(context, frameInFlightIndex, transferRequestSyncInfo);
    if (!submitted)
        return false;

    if (!condition::RegisterTransferWait(context, targetCommandBuffer, controller.getHandle(frameInFlightIndex),
                                         semaphoreRecord, controller.waitStage()))
    {
        logging::warning("StarObject: failed to register transfer wait for ", label,
                         "; skipping rendering-context registration");
        return false;
    }

    return true;
}
} // namespace star::core
