#pragma once

#include "starlight/core/actions/SwapMaterialAction.hpp"
#include "starlight/core/condition/Condition.hpp"
#include "starlight/core/condition/ConditionStateReport.hpp"
#include "starlight/core/condition/ReadinessCondition.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace star
{
/// @brief How many pre-recording actions one pass can park.
inline constexpr std::size_t k_MaxPreRecordActions{3};

/// @brief How many owners one pre-recording action's conditions may hold.
inline constexpr std::size_t k_MaxConditionsPerAction{3};

/// @brief Actions with attached conditions. The conditions are checked before a command buffer is recorded and the
/// action is consulted with their verdict; a terminal action is dropped.
class PreRecordActions
{
  public:
    /// @brief Park @p action together with the conditions it awaits.
    /// @returns false when @p conditions is empty or holds too many owners, or the action pool is full; nothing was
    /// parked then.
    bool add(core::actions::SwapMaterialAction action, star::core::condition::ReadinessCondition conditions,
             core::condition::ConditionPolicy policy = {}) noexcept;

    /// @brief Evaluate every registered condition once; consult or drop each parked action per its verdict.
    [[nodiscard]] star::core::condition::ConditionStateReport runAll();

  private:
    struct Entry
    {
        core::actions::SwapMaterialAction action;
        star::core::condition::ReadinessCondition conditions;
        core::condition::ConditionPolicy policy{};
    };

    std::array<std::optional<Entry>, k_MaxPreRecordActions> m_entries{};
    std::size_t m_actionCount{0};
};
} // namespace star
