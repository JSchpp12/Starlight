#include "internals/PreRecordActions.hpp"

#include <utility>

namespace star
{
bool PreRecordActions::add(core::actions::SwapMaterialAction action,
                           star::core::condition::ReadinessCondition conditions) noexcept
{
    if (conditions.empty() || conditions.count() > k_MaxConditionsPerAction)
        return false;

    if (m_actionCount == k_MaxPreRecordActions)
        return false;

    m_entries[m_actionCount++] = Entry{.action = std::move(action), .conditions = std::move(conditions)};
    return true;
}

star::core::condition::ConditionStateReport PreRecordActions::runAll()
{
    star::core::condition::ConditionStateReport report;

    std::size_t keptEntries = 0;
    for (std::size_t i = 0; i < m_actionCount; ++i)
    {
        auto &entry = *m_entries[i];
        const star::core::condition::ConditionState verdict = entry.conditions.evaluate(report);

        if (!entry.action.consult(verdict))
        {
            if (keptEntries != i)
                m_entries[keptEntries] = std::move(m_entries[i]);
            ++keptEntries;
        }
    }
    m_actionCount = keptEntries;

    return report;
}
} // namespace star
