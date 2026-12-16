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

/// @brief How a pass-wide wait condition reacts when one of its owners fails readiness.
enum class ConditionFailureMode : std::uint8_t
{
    /// @brief Report the failure so the owning pass records empty and retries its conditions next frame.
    RecordEmptyAndRetryNextFrame,
    /// @brief Log and abort the process when the condition fails.
    Terminate
};

/// @brief A polled condition evaluated in place at a container's evaluation point.
template <typename T>
concept PolledCondition = requires(T &condition, ConditionStateReport &report) {
    { condition.evaluate(report) } -> std::same_as<ConditionState>;
    { condition.empty() } -> std::same_as<bool>;
};
} // namespace star::core::condition
