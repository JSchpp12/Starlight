#include "starlight/core/condition/ConditionHandler.hpp"

#include "core/Exceptions.hpp"
#include "starlight/core/helper/readiness_condition/ReadinessConditionHelpers.hpp"

#include <exception>
#include <utility>

namespace star::core::condition
{
namespace ConditionHandler
{
ConditionResolution resolve(ReadinessCondition &condition, ConditionPolicy policy)
{
    ConditionResolution result;

    ConditionStateReport attemptReport{};
    ConditionState state = condition.evaluate(attemptReport);
    const bool hadFailure = attemptReport.failedCount > 0;
    const bool hadPending = attemptReport.pendingCount > 0;

    if (hadPending && policy.pending == PendingPolicy::WaitForReady)
    {
        ConditionState waitState = ConditionState::Failed;
        try
        {
            waitState = condition.waitForReady();
        }
        catch (...)
        {
            // A wait failure is reported as a failed readiness condition.
            waitState = ConditionState::Failed;
        }

        if (waitState == ConditionState::Failed)
        {
            ConditionStateReport failureReport{};
            failureReport.failed = attemptReport.failed;
            failureReport.failedCount = attemptReport.failedCount;
            for (const auto &[owner, readiness] : condition.entries())
            {
                if (star::core::TryCheckReadiness(owner, readiness) != ConditionState::Ready)
                    failureReport.addFailed(owner);
            }
            attemptReport = failureReport;
            state = ConditionState::Failed;
            condition.clear();
        }
        else
        {
            // Ready, or Pending when the wait could not resolve every owner: re-evaluate to refresh the report,
            // retire resolved owners, and retain any still-pending ones.
            ConditionStateReport postWaitReport{};
            postWaitReport.failed = attemptReport.failed;
            postWaitReport.failedCount = attemptReport.failedCount;
            state = condition.evaluate(postWaitReport);
            if (hadFailure)
                state = ConditionState::Failed;
            attemptReport = postWaitReport;
        }
    }
    else if (hadFailure)
    {
        state = ConditionState::Failed;
    }

    result.state = state;

    if (result.state == ConditionState::Failed && policy.failure == FailurePolicy::Error)
    {
        STAR_THROW("ConditionHandler: readiness condition failed with Error policy");
    }

    if (policy.pending == PendingPolicy::RecordAnywayAndRetryNextFrame)
    {
        // This mode records anyway and retries pending owners; report nothing either way.
        result.report = ConditionStateReport{};
    }
    else
    {
        result.report = attemptReport;
        if (policy.failure == FailurePolicy::Ignore)
        {
            result.report.failedCount = 0;
            if (result.state == ConditionState::Failed)
                result.report.pendingCount = 0;
        }
    }

    result.retainCondition = !condition.empty();
    return result;
}
} // namespace ConditionHandler
} // namespace star::core::condition
