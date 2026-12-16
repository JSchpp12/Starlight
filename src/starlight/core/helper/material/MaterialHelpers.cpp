#include "starlight/core/helper/material/MaterialHelpers.hpp"

#include "core/device/DeviceContext.hpp"
#include "starlight/core/helper/device/DeviceHelpers.hpp"

#include <exception>

namespace star::core
{
std::optional<std::string> PrepareResourceDefinition(const setup::RenderResourceSetup::PrepRequest &prep,
                                                     core::device::DeviceContext &context,
                                                     setup::RenderResourceSetup::ResourcePrepDefinition &definition)
{
    try
    {
        if (prep.prepare)
            prep.prepare(context, definition);
    }
    catch (const std::exception &e)
    {
        return std::string{e.what()};
    }

    return std::nullopt;
}

void ReleasePreparedDefinitionAssumeDeviceIdle(core::device::StarDevice *device, core::device::DeviceContext &context,
                                               setup::RenderResourceSetup::ResourcePrepDefinition &definition)
{
    WaitForDeviceIdle(device);
    definition.releaseAssumeDeviceIdle(context);
}

void AbandonSwapDefinition(core::device::DeviceContext &context, const Handle &pass,
                           setup::RenderResourceSetup::DefinitionId definitionId,
                           const std::optional<core::graphics::SemaphoreSyncPoint> &gate)
{
    auto &passRecord = context.getManagerCommandBuffer().m_manager.get(pass);
    passRecord.abandon(definitionId, gate.value_or(core::graphics::SemaphoreSyncPoint{}));
}
} // namespace star::core
