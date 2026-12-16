#pragma once

#include "starlight/core/condition/Condition.hpp"

#include <vulkan/vulkan.hpp>

namespace star
{
struct Handle;

namespace core::device
{
class DeviceContext;
}

namespace setup
{
struct TransferWait;
}
} // namespace star

namespace star::core::condition
{
class ReadinessCondition;

/// @brief Register a pass's one-time GPU wait on a transfer and ensure the transfer is CPU-published before the
/// finalization buffer records.
/// @param context Device context that owns the pass's command buffer and the engine command bus.
/// @param pass Command buffer of the pass that consumes the transferred resource.
/// @param resource Image-manager, Buffer-manager, or legacy `"stBuffer"` ManagerRenderResource handle.
/// @param semaphoreRecord Semaphore-manager record of the transfer timeline the pass must wait on. The synchronizer
/// resolves the vk::Semaphore and timeline value from the record when the pass submits.
/// @param stages Pipeline stages that consume the resource.
/// @param failureMode Reaction used when the pass-wide readiness condition fails.
/// @returns false when a handle is uninitialized or the pass rejects the one-time GPU wait; true when registered.
bool RegisterTransferWait(
    core::device::DeviceContext &context, Handle pass, Handle resource, Handle semaphoreRecord,
    vk::PipelineStageFlags stages = vk::PipelineStageFlagBits::eVertexShader |
                                    vk::PipelineStageFlagBits::eFragmentShader,
    ConditionFailureMode failureMode = ConditionFailureMode::RecordEmptyAndRetryNextFrame) noexcept;

/// @brief Build the CPU readiness condition for a transfer wait.
/// @details Infers Image/Buffer/legacy readiness from the resource handle type. The GPU timeline wait is a separate
/// concern.
[[nodiscard]] ReadinessCondition MakeTransferReadinessCondition(core::device::DeviceContext &context,
                                                                const setup::TransferWait &wait);
} // namespace star::core::condition
