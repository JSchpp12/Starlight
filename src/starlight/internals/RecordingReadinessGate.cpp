#include "internals/RecordingReadinessGate.hpp"

#include "starlight/core/logging/LoggingFactory.hpp"

#include <exception>
#include <utility>

namespace star
{
bool RecordingReadinessGate::insert(Condition condition,
                                    star::core::condition::ConditionFailureMode failureMode) noexcept
{
    m_conditions.push_back(Entry{.condition = std::move(condition), .failureMode = failureMode});
    return true;
}

star::core::condition::ConditionStateReport RecordingReadinessGate::evaluate() noexcept
{
    star::core::condition::ConditionStateReport report;

    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_conditions.size(); ++i)
    {
        auto &entry = m_conditions[i];
        const auto state =
            std::visit([&report](auto &condition) { return condition.evaluate(report); }, entry.condition);

        if (state == star::core::condition::ConditionState::Failed &&
            entry.failureMode == star::core::condition::ConditionFailureMode::Terminate)
        {
            core::logging::error(
                "RecordingReadinessGate: a readiness condition failed with Terminate policy; aborting");
            std::terminate();
        }

        const bool finished = std::visit([](const auto &condition) { return condition.empty(); }, entry.condition);
        if (!finished)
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
