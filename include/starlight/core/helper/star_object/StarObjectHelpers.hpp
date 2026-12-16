#pragma once

#include "starlight/core/graphics/GPUWorkSyncInfo.hpp"

#include <star_common/Handle.hpp>

#include <cstdint>

namespace star::ManagerController::RenderResource
{
class Buffer;
}

namespace star::core::device
{
class DeviceContext;
}

namespace star::core
{
/// @brief Submit an instance-buffer update when needed and register its transfer wait on @p targetCommandBuffer.
/// @returns true when the update was submitted and its transfer wait was registered.
bool SubmitAndRegisterInstanceTransferWait(core::device::DeviceContext &context, uint8_t frameInFlightIndex,
                                           const Handle &targetCommandBuffer,
                                           const graphics::SemaphoreSyncPoint &transferRequestSyncInfo,
                                           ManagerController::RenderResource::Buffer &controller, const char *label);
} // namespace star::core
