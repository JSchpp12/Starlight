#pragma once

#include "starlight/core/condition/Condition.hpp"
#include "starlight/core/condition/ConditionStateReport.hpp"
#include "starlight/core/condition/ReadinessCondition.hpp"

#include <boost/container/small_vector.hpp>

#include <cstddef>
#include <variant>

namespace star
{
/// @brief Inline capacity of RecordingReadinessGate; the container may grow beyond this on the heap.
inline constexpr std::size_t k_MaxRecordingReadinessGate{3};

/// @brief CPU readiness conditions gating command-buffer recording, each with its own failure policy.
class RecordingReadinessGate
{
  public:
    using Condition = std::variant<star::core::condition::ReadinessCondition>;

    /// @brief Insert @p condition with the reaction applied when one of its owners fails readiness.
    bool insert(Condition condition,
                star::core::condition::ConditionFailureMode failureMode =
                    star::core::condition::ConditionFailureMode::RecordEmptyAndRetryNextFrame) noexcept;

    /// @brief Check every registered condition once, where it is stored.
    [[nodiscard]] star::core::condition::ConditionStateReport evaluate() noexcept;

    [[nodiscard]] bool empty() const noexcept
    {
        return m_conditions.empty();
    }

    void clear() noexcept
    {
        m_conditions.clear();
    }

  private:
    struct Entry
    {
        Condition condition;
        star::core::condition::ConditionFailureMode failureMode{
            star::core::condition::ConditionFailureMode::RecordEmptyAndRetryNextFrame};
    };

    boost::container::small_vector<Entry, k_MaxRecordingReadinessGate> m_conditions;
};
} // namespace star
