#pragma once

#include "starlight/core/condition/Condition.hpp"
#include "starlight/core/condition/ConditionStateReport.hpp"
#include "starlight/core/condition/ReadinessCondition.hpp"

namespace star::core::condition
{
/// @brief Outcome of processing one readiness condition under a failure mode.
struct ConditionResolution
{
    /// @brief Condition state after any mode-specific waiting. Pending when still unresolved.
    ConditionState state{ConditionState::Ready};
    /// @brief Report to merge into the caller's recording gate. Suppressed for RecordAnywayAndRetryNextFrame.
    ConditionStateReport report{};
    /// @brief True when pending owners should stay registered for retry next frame.
    bool retainCondition{false};
};

/// @brief Shared readiness-condition processing used by command-buffer gates and pre-record actions.
namespace ConditionHandler
{
/// @brief Evaluate @p condition according to @p policy, waiting when WaitForReady is selected.
[[nodiscard]] ConditionResolution resolve(ReadinessCondition &condition, ConditionPolicy policy);
} // namespace ConditionHandler
} // namespace star::core::condition
