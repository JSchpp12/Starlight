#pragma once

#include "starlight/core/renderer/FrameData.hpp"

#include <star_common/Handle.hpp>

#include <span>

namespace star::core::device
{
class DeviceContext;
}

namespace star::core::renderer
{
class RenderingContext;
}

namespace star::core
{
/// @brief Register each pending transfer wait on @p commandBuffer and track its resource in the rendering context.
void RegisterPendingTransferWaits(core::device::DeviceContext &context, const Handle &commandBuffer,
                                  std::span<const renderer::FrameData::PendingWait> waits,
                                  renderer::RenderingContext &renderingContext, const char *phaseName);
} // namespace star::core
