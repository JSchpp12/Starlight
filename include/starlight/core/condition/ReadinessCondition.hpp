#pragma once

#include "starlight/core/condition/Condition.hpp"

#include <absl/container/flat_hash_map.h>
#include <star_common/Handle.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <variant>

namespace star::core::device
{
class DeviceContext;
}
namespace star::core::device::manager
{
class Image;
class Buffer;
class Shader;
class Pipeline;
} // namespace star::core::device::manager

namespace star::core::condition
{

/// @brief Texture published by the Image manager.
struct ImageReadiness
{
    core::device::manager::Image *manager{nullptr};
    [[nodiscard]] ConditionState check(const Handle &resource) const;
};

/// @brief Buffer published by the Buffer manager.
struct BufferReadiness
{
    core::device::manager::Buffer *manager{nullptr};
    [[nodiscard]] ConditionState check(const Handle &resource) const;
};

/// @brief Legacy ManagerRenderResource buffer (engine vertex/instance/uniform buffers).
struct RenderResourceBufferReadiness
{
    Handle deviceID{};
    [[nodiscard]] ConditionState check(const Handle &resource) const;
};

/// @brief Shader compiled by the Shader manager. The compile worker publishes the record-level future, so this check
/// is pump-free.
struct ShaderReadiness
{
    core::device::manager::Shader *manager{nullptr};
    [[nodiscard]] ConditionState check(const Handle &resource) const;
};

/// @brief Pipeline built by the Pipeline manager.
/// @details The build is queued from the main-thread completion path, so a blocking wait must pump complete messages
/// to let the shader-completion trigger queue the build.
struct PipelineReadiness
{
    core::device::manager::Pipeline *manager{nullptr};
    core::device::DeviceContext *context{nullptr};
    [[nodiscard]] ConditionState check(const Handle &resource) const;
};

using ReadinessVariant =
    std::variant<ImageReadiness, BufferReadiness, RenderResourceBufferReadiness, ShaderReadiness, PipelineReadiness>;

/// @brief Check one readiness probe for a resource handle.
[[nodiscard]] ConditionState CheckReadiness(const Handle &resource, const ReadinessVariant &readiness);

/// @brief A CPU readiness condition: owner (resource) handles tracked internally, each with its readiness probe.
/// @details Host-side only; GPU submission ordering is carried separately by GpuTimelineWait. Registering the same
/// owner again replaces its probe, so callers never need to dedup by handle.
class ReadinessCondition
{
  public:
    ReadinessCondition() = default;
    ReadinessCondition(Handle owner, ReadinessVariant readiness);

    /// @brief Register the readiness check for @p owner; an existing entry for the same owner is overwritten, so
    /// the latest registration wins.
    void add(Handle owner, ReadinessVariant readiness);

    using ReadinessMap = absl::flat_hash_map<Handle, ReadinessVariant, HandleHash>;
    /// @brief Registered owner/probe pairs; to combine another condition, iterate these and register each via add().
    [[nodiscard]] const ReadinessMap &entries() const noexcept
    {
        return m_readinessByOwner;
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return m_readinessByOwner.empty();
    }

    [[nodiscard]] std::size_t count() const noexcept
    {
        return m_readinessByOwner.size();
    }

    void clear() noexcept
    {
        m_readinessByOwner.clear();
    }

    /// @brief Check every registered owner once, retaining pending owners and reporting failed ones.
    /// @returns Failed if any owner failed, Pending if any owner remains pending, otherwise Ready.
    [[nodiscard]] ConditionState evaluate(ConditionStateReport &report);

    /// @brief Check one owner's current readiness; an unknown owner is Failed.
    [[nodiscard]] ConditionState check(const Handle &owner) const;

    /// @brief Aggregate state over every registered owner: Failed if any failed, Pending if any pending, else Ready.
    [[nodiscard]] ConditionState check() const;

    /// @brief Block until every pending owner becomes ready or failed using each resource's native wait primitive.
    void waitForReady();

  private:
    ReadinessMap m_readinessByOwner;
};

/// @brief Poll a condition until it is Ready, fails, or the deadline passes.
[[nodiscard]] ConditionState EvaluateReadiness(const ReadinessCondition &condition,
                                               std::chrono::steady_clock::time_point deadline);

/// @brief Blocking convenience: true only when the condition becomes ready before the timeout.
[[nodiscard]] bool WaitForReadiness(const ReadinessCondition &condition, std::chrono::milliseconds timeout);
} // namespace star::core::condition
