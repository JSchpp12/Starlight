#include "starlight/core/helper/star_mesh/StarMeshHelpers.hpp"

#include "StarBuffers/Buffer.hpp"
#include "core/device/DeviceContext.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "managers/ManagerRenderResource.hpp"
#include "starlight/core/condition/RegisterTransferWait.hpp"

namespace star::core
{
void RegisterMeshBufferTransferWait(core::device::DeviceContext &context, const Handle &commandBuffer,
                                    const Handle &buffer, vk::PipelineStageFlags stages)
{
    if (!buffer.isInitialized())
        return;

    const auto *record = context.getManagerRenderResource().get<StarBuffers::Buffer>(context.getDeviceID(), buffer);
    if (record == nullptr || !record->gpuWorkDoneSignal.has_value())
        return;

    if (!condition::RegisterTransferWait(context, commandBuffer, buffer, record->gpuWorkDoneSignal->record, stages))
        logging::warning("StarMesh: failed to register transfer wait for buffer ", buffer.getID());
}
} // namespace star::core
