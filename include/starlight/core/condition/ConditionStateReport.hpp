#pragma once

#include <star_common/Handle.hpp>

#include <array>
#include <cstddef>

namespace star::core::condition
{
/// @brief How many failed resources one evaluation reports; failures beyond this are dropped from the report.
inline constexpr std::size_t k_MaxReportedFailures{3};

/// @brief Outcome of one CPU readiness evaluation: the first failed resources and how many conditions remain pending.
struct ConditionStateReport
{
    /// @brief The first k_MaxReportedFailures failed resources, in evaluation order.
    std::array<Handle, k_MaxReportedFailures> failed{};
    std::size_t failedCount{0};
    std::size_t pendingCount{0};

    /// @brief Record a failed resource; failures past the first k_MaxReportedFailures are dropped.
    void addFailed(const Handle &resource) noexcept
    {
        if (failedCount < failed.size())
            failed[failedCount++] = resource;
    }

    /// @brief Fold another report into this one.
    void merge(const ConditionStateReport &other) noexcept
    {
        for (std::size_t i = 0; i < other.failedCount; ++i)
            addFailed(other.failed[i]);
        pendingCount += other.pendingCount;
    }

    [[nodiscard]] bool hasFailed() const noexcept
    {
        return failedCount != 0;
    }

    [[nodiscard]] bool isReady() const noexcept
    {
        return failedCount == 0 && pendingCount == 0;
    }
};
} // namespace star::core::condition
