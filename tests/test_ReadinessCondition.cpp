#include <gtest/gtest.h>

#include <starlight/core/condition/ConditionStateReport.hpp>
#include <starlight/core/condition/ReadinessCondition.hpp>
#include <starlight/internals/RecordingReadinessGate.hpp>

#include <chrono>
#include <vector>

namespace
{
star::Handle MakeHandle(uint32_t id = 1)
{
    return star::Handle{.type = 1, .id = id};
}
} // namespace

static_assert(star::core::condition::PolledCondition<star::core::condition::ReadinessCondition>);

TEST(ReadinessCondition, EmptyConditionIsReady)
{
    EXPECT_EQ(star::core::condition::EvaluateReadiness(star::core::condition::ReadinessCondition{},
                                                       std::chrono::steady_clock::now()),
              star::core::condition::ConditionState::Ready);
    EXPECT_TRUE(star::core::condition::WaitForReadiness(star::core::condition::ReadinessCondition{},
                                                        std::chrono::milliseconds(1)));
}

TEST(ReadinessCondition, MissingManagersFail)
{
    const auto handle = MakeHandle();

    EXPECT_EQ(star::core::condition::ImageReadiness{nullptr}.check(handle),
              star::core::condition::ConditionState::Failed);
    EXPECT_EQ(star::core::condition::BufferReadiness{nullptr}.check(handle),
              star::core::condition::ConditionState::Failed);
    EXPECT_EQ(star::core::condition::ShaderReadiness{nullptr}.check(handle),
              star::core::condition::ConditionState::Failed);
    const auto pipelineState = star::core::condition::PipelineReadiness{nullptr, nullptr}.check(handle);
    EXPECT_EQ(pipelineState, star::core::condition::ConditionState::Failed);
    EXPECT_EQ(star::core::condition::RenderResourceBufferReadiness{}.check(handle),
              star::core::condition::ConditionState::Failed);
}

TEST(ReadinessCondition, ConditionAndWaitReportFailure)
{
    const auto handle = MakeHandle();
    const star::core::condition::ReadinessCondition condition{handle, star::core::condition::PipelineReadiness{}};

    EXPECT_EQ(condition.check(), star::core::condition::ConditionState::Failed);
    EXPECT_FALSE(star::core::condition::WaitForReadiness(condition, std::chrono::milliseconds(1)));
}

TEST(ReadinessCondition, DeduplicatesByOwnerAndReportsFailures)
{
    const auto handle = MakeHandle(7);

    star::core::condition::ReadinessCondition condition;
    condition.add(handle, star::core::condition::ImageReadiness{});
    condition.add(handle, star::core::condition::ImageReadiness{});
    ASSERT_EQ(condition.count(), 1u);

    star::RecordingReadinessGate container;
    container.insert(std::move(condition));

    const auto result = container.evaluate();
    ASSERT_EQ(result.failedCount, 1u);
    EXPECT_TRUE(result.failed[0] == handle);
    EXPECT_EQ(result.pendingCount, 0u);
    EXPECT_TRUE(container.empty());
}

TEST(RecordingReadinessGate, AcceptsReadinessCondition)
{
    const auto handle = MakeHandle(9);
    star::RecordingReadinessGate container;
    container.insert(star::core::condition::ReadinessCondition{handle, star::core::condition::ImageReadiness{}});

    const auto result = container.evaluate();
    ASSERT_EQ(result.failedCount, 1u);
    EXPECT_TRUE(result.failed[0] == handle);
    EXPECT_TRUE(container.empty());
}

TEST(RecordingReadinessGate, ReportsOnlyTheFirstFailures)
{
    star::core::condition::ConditionStateReport result;
    for (uint32_t id = 1; id <= 4; ++id)
        result.addFailed(MakeHandle(id));

    ASSERT_EQ(result.failedCount, star::core::condition::k_MaxReportedFailures);
    EXPECT_TRUE(result.failed[0] == MakeHandle(1));
    EXPECT_TRUE(result.failed[1] == MakeHandle(2));
    EXPECT_TRUE(result.failed[2] == MakeHandle(3));
}
