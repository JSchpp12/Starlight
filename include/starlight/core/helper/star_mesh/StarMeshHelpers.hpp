#pragma once

#include <star_common/Handle.hpp>

#include <vulkan/vulkan.hpp>

namespace star::core::device
{
class DeviceContext;
}

namespace star::core
{
/// @brief Register the GPU work-done wait of a render-resource buffer on @p commandBuffer when it has one.
void RegisterMeshBufferTransferWait(core::device::DeviceContext &context, const Handle &commandBuffer,
                                    const Handle &buffer, vk::PipelineStageFlags stages);
} // namespace star::core
