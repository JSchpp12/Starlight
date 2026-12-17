#pragma once

#include "starlight/core/condition/ConditionStateReport.hpp"

#include <concepts>
#include <cstdint>

namespace star::core::condition
{
/// @brief Outcome of one condition evaluation.
enum class ConditionState : std::uint8_t
{
    Ready,
    Pending,
    Failed
};

/// @brief What a condition owner does while one of its owners is still pending.
enum class PendingPolicy : std::uint8_t
{
    /// @brief Block on the underlying readiness primitive until the condition resolves.
    WaitForReady,
    /// @brief Allow the owning pass to record anyway, but retain pending conditions and retry them next frame.
    RecordAnywayAndRetryNextFrame
};

/// @brief What a condition owner does when a condition resolves as failed.
enum class FailurePolicy : std::uint8_t
{
    /// @brief Report the failure so the owning pass records empty.
    Block,
    /// @brief Ignore the failure and continue.
    Ignore,
    /// @brief Log and throw via STAR_THROW.
    Error
};

/// @brief Combined pending/failure policy for a gate or parked action.
struct ConditionPolicy
{
    PendingPolicy pending{PendingPolicy::WaitForReady};
    FailurePolicy failure{FailurePolicy::Block};
};

/// @brief A polled condition evaluated in place at a container's evaluation point.
template <typename T>
concept PolledCondition = requires(T &condition, ConditionStateReport &report) {
    { condition.evaluate(report) } -> std::same_as<ConditionState>;
    { condition.empty() } -> std::same_as<bool>;
};
} // namespace star::core::condition
