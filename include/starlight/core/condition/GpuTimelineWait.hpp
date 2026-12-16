#pragma once

#include <star_common/Handle.hpp>

#include <vulkan/vulkan.hpp>

namespace star::core::condition
{
/// @brief One GPU submission-order dependency: the pass must wait on a transfer timeline before executing @c stages.
struct GpuTimelineWait
{
    /// @brief Semaphore-manager record of the transfer's timeline; resolved to the live semaphore on submission.
    Handle semaphoreRecord;
    vk::PipelineStageFlags stages =
        vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader;
};
} // namespace star::core::condition
