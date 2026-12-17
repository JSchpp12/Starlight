#include "internals/PreRecordActions.hpp"

#include "starlight/core/condition/ConditionHandler.hpp"

#include <utility>

namespace star
{
bool PreRecordActions::add(core::actions::SwapMaterialAction action,
                           star::core::condition::ReadinessCondition conditions,
                           core::condition::ConditionPolicy policy) noexcept
{
    if (conditions.empty() || conditions.count() > k_MaxConditionsPerAction)
        return false;

    if (m_actionCount == k_MaxPreRecordActions)
        return false;

    m_entries[m_actionCount++] =
        Entry{.action = std::move(action), .conditions = std::move(conditions), .policy = policy};
    return true;
}

star::core::condition::ConditionStateReport PreRecordActions::runAll()
{
    using star::core::condition::ConditionState;
    using star::core::condition::ConditionStateReport;
    using star::core::condition::FailurePolicy;

    ConditionStateReport report;

    const std::size_t oldActionCount = m_actionCount;
    std::size_t keptEntries = 0;
    for (std::size_t i = 0; i < oldActionCount; ++i)
    {
        auto &entry = *m_entries[i];
        const auto resolution = star::core::condition::ConditionHandler::resolve(entry.conditions, entry.policy);
        report.merge(resolution.report);

        bool keep = false;
        if (resolution.state == ConditionState::Pending)
        {
            if (!resolution.retainCondition)
            {
                // No pending owner remains, so the swap cannot commit; clean up its resources.
                entry.action.rollback();
            }
            else
            {
                keep = true;
            }
        }
        else if (resolution.state == ConditionState::Failed && entry.policy.failure == FailurePolicy::Ignore)
        {
            // Ignore means the pass keeps recording, but a failed swap still cleans up via rollback rather than
            // applying the unready resource or consulting the action's Terminate failure mode.
            entry.action.rollback();
        }
        else
        {
            keep = !entry.action.consult(resolution.state);
        }

        if (keep)
        {
            if (keptEntries != i)
                m_entries[keptEntries] = std::move(m_entries[i]);
            ++keptEntries;
        }
    }

    for (std::size_t i = keptEntries; i < oldActionCount; ++i)
    {
        m_entries[i].reset();
    }

    m_actionCount = keptEntries;

    return report;
}
} // namespace star
