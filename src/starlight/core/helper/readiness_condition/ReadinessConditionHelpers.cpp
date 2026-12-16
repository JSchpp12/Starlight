#include "starlight/core/helper/readiness_condition/ReadinessConditionHelpers.hpp"

namespace star::core
{
condition::ConditionState TryCheckReadiness(const Handle &resource,
                                            const condition::ReadinessVariant &readiness) noexcept
{
    try
    {
        return condition::CheckReadiness(resource, readiness);
    }
    catch (...)
    {
        return condition::ConditionState::Failed;
    }
}

void AddReadinessConditions(condition::ReadinessCondition &destination, const condition::ReadinessCondition &source)
{
    if (&destination == &source)
        return;

    for (const auto &[owner, readiness] : source.entries())
        destination.add(owner, readiness);
}
} // namespace star::core
