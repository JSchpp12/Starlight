#pragma once

#include <starlight/core/condition/ReadinessCondition.hpp>
#include <starlight/core/helper/readiness_condition/ReadinessConditionHelpers.hpp>

#include <star_common/Handle.hpp>
#include <star_common/IServiceCommand.hpp>

#include <string_view>
#include <utility>
#include <vector>

namespace star::command_order
{
namespace force_cpu_recording_wait
{
inline constexpr const char *GetTypeName()
{
    return "coFCW";
}
} // namespace force_cpu_recording_wait

/// @brief Require a command buffer to block until transfer resources are CPU-published before it records.
struct ForceCPURecordingWait : public star::common::IServiceCommand
{
    static constexpr std::string_view GetUniqueTypeName()
    {
        return force_cpu_recording_wait::GetTypeName();
    }

    ForceCPURecordingWait() = default;

    explicit ForceCPURecordingWait(Handle pass) : pass(std::move(pass))
    {
    }

    ForceCPURecordingWait &setPass(Handle value)
    {
        pass = std::move(value);
        return *this;
    }

    ForceCPURecordingWait &addResource(Handle value)
    {
        resources.push_back(std::move(value));
        return *this;
    }

    ForceCPURecordingWait &addCondition(const star::core::condition::ReadinessCondition &condition)
    {
        core::AddReadinessConditions(conditions, condition);
        return *this;
    }

    ForceCPURecordingWait &setFailureMode(star::core::condition::ConditionFailureMode value)
    {
        failureMode = value;
        return *this;
    }

    Handle pass{};
    /// @brief Resources whose readiness kind is inferred from the handle type.
    std::vector<Handle> resources{};
    /// @brief Explicitly typed readiness conditions (take precedence over inferred ones for the same resource).
    star::core::condition::ReadinessCondition conditions{};
    /// @brief Reaction used when the registered pass-wide wait conditions fail.
    star::core::condition::ConditionFailureMode failureMode{
        star::core::condition::ConditionFailureMode::RecordEmptyAndRetryNextFrame};
};
} // namespace star::command_order
