#pragma once

#include "starlight/core/condition/ReadinessCondition.hpp"

namespace star::core
{
/// @brief Check one readiness probe, mapping any exception to Failed.
condition::ConditionState TryCheckReadiness(const Handle &resource,
                                            const condition::ReadinessVariant &readiness) noexcept;

/// @brief Copy every owner/probe pair from @p source into @p destination (latest registration wins).
void AddReadinessConditions(condition::ReadinessCondition &destination, const condition::ReadinessCondition &source);
} // namespace star::core
