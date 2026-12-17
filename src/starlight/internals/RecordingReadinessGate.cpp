#include "internals/RecordingReadinessGate.hpp"

#include "starlight/core/condition/ConditionHandler.hpp"

#include <utility>

namespace star
{
bool RecordingReadinessGate::insert(Condition condition, star::core::condition::ConditionPolicy policy) noexcept
{
    m_conditions.push_back(Entry{.condition = std::move(condition), .policy = policy});
    return true;
}

star::core::condition::ConditionStateReport RecordingReadinessGate::evaluate()
{
    star::core::condition::ConditionStateReport report;

    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_conditions.size(); ++i)
    {
        auto &entry = m_conditions[i];

        const auto resolution = std::visit(
            [&entry](auto &condition) {
                return star::core::condition::ConditionHandler::resolve(condition, entry.policy);
            },
            entry.condition);

        report.merge(resolution.report);

        if (resolution.retainCondition)
        {
            if (kept != i)
                m_conditions[kept] = std::move(entry);
            ++kept;
        }
    }

    m_conditions.resize(kept);
    return report;
}
} // namespace star
