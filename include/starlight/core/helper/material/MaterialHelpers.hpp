#pragma once

#include "starlight/core/graphics/GPUWorkSyncInfo.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"

#include <star_common/Handle.hpp>

#include <optional>
#include <string>

namespace star::core::device
{
class DeviceContext;
class StarDevice;
} // namespace star::core::device

namespace star::core
{
/// @brief Run a resource prep request, capturing a thrown std::exception as the returned error message.
/// @returns empty on success, otherwise the exception message.
std::optional<std::string> PrepareResourceDefinition(const setup::RenderResourceSetup::PrepRequest &prep,
                                                     core::device::DeviceContext &context,
                                                     setup::RenderResourceSetup::ResourcePrepDefinition &definition);

/// @brief Wait for the device to be idle and release a definition that will never be recorded.
void ReleasePreparedDefinitionAssumeDeviceIdle(core::device::StarDevice *device, core::device::DeviceContext &context,
                                               setup::RenderResourceSetup::ResourcePrepDefinition &definition);

/// @brief Abandon an unrecorded swap definition on the pass it was added to.
void AbandonSwapDefinition(core::device::DeviceContext &context, const Handle &pass,
                           setup::RenderResourceSetup::DefinitionId definitionId,
                           const std::optional<core::graphics::SemaphoreSyncPoint> &gate);
} // namespace star::core
