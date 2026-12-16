#include "starlight/core/helper/render_phase/RenderPhaseHelpers.hpp"

#include "core/logging/LoggingFactory.hpp"
#include "starlight/core/condition/RegisterTransferWait.hpp"
#include "starlight/core/device/DeviceContext.hpp"
#include "starlight/core/renderer/RenderingContext.hpp"

namespace star::core
{
void RegisterPendingTransferWaits(core::device::DeviceContext &context, const Handle &commandBuffer,
                                  std::span<const renderer::FrameData::PendingWait> waits,
                                  renderer::RenderingContext &renderingContext, const char *phaseName)
{
    for (const auto &wait : waits)
    {
        if (!condition::RegisterTransferWait(context, commandBuffer, wait.transferTargetResource, wait.record,
                                             wait.waitStage))
        {
            logging::warning(phaseName, ": failed to register transfer wait for resource ",
                             wait.transferTargetResource.getID());
            continue;
        }

        renderingContext.addBufferToRenderingContext(context, wait.transferTargetResource);
    }
}
} // namespace star::core
