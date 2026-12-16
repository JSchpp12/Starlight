#include <gtest/gtest.h>

#include <starlight/core/transfer/ReadinessCondition.hpp>
#include <starlight/core/transfer/ReadinessReport.hpp>
#include <starlight/internals/PassWaitConditions.hpp>

#include <chrono>
#include <vector>

namespace
{
star::Handle MakeHandle(uint32_t id = 1)
{
    return star::Handle{.type = 1, .id = id};
}
} // namespace

TEST(ReadinessCondition, EmptyConditionListIsReady)
{
    EXPECT_EQ(star::EvaluateReadiness({}, std::chrono::steady_clock::now()), star::ReadinessState::Ready);
    EXPECT_TRUE(star::WaitForReadiness({}, std::chrono::milliseconds(1)));
}

TEST(ReadinessCondition, MissingManagersFail)
{
    const auto handle = MakeHandle();

    EXPECT_EQ(star::ImageReadiness{nullptr}.check(handle), star::ReadinessState::Failed);
    EXPECT_EQ(star::BufferReadiness{nullptr}.check(handle), star::ReadinessState::Failed);
    EXPECT_EQ(star::ShaderReadiness{nullptr}.check(handle), star::ReadinessState::Failed);
    const auto pipelineState = star::PipelineReadiness{nullptr, nullptr}.check(handle);
    EXPECT_EQ(pipelineState, star::ReadinessState::Failed);
    EXPECT_EQ(star::RenderResourceBufferReadiness{}.check(handle), star::ReadinessState::Failed);
}

TEST(ReadinessCondition, ConditionAndWaitReportFailure)
{
    const auto handle = MakeHandle();
    const std::vector<star::ReadinessCondition> conditions{
        star::ReadinessCondition{.resource = handle, .readiness = star::PipelineReadiness{}}};

    EXPECT_EQ(conditions.front().check(), star::ReadinessState::Failed);
    EXPECT_FALSE(star::WaitForReadiness(conditions, std::chrono::milliseconds(1)));
}

TEST(PassWaitConditions, DeduplicatesByResourceAndReturnsFailures)
{
    const auto handle = MakeHandle(7);
    const std::vector<star::ReadinessCondition> waits{
        star::ReadinessCondition{.resource = handle, .readiness = star::ImageReadiness{}}};

    star::PassWaitConditions container;
    container.insert(waits);
    container.insert(waits);

    const auto result = container.evaluate();
    ASSERT_EQ(result.failedCount, 1u);
    EXPECT_TRUE(result.failed[0] == handle);
    EXPECT_EQ(result.pendingCount, 0u);
    EXPECT_TRUE(container.empty());
}

TEST(PassWaitConditions, ReportsOnlyTheFirstFailures)
{
    star::ReadinessReport result;
    for (uint32_t id = 1; id <= 4; ++id)
        result.addFailed(MakeHandle(id));

    ASSERT_EQ(result.failedCount, star::k_MaxReportedFailures);
    EXPECT_TRUE(result.failed[0] == MakeHandle(1));
    EXPECT_TRUE(result.failed[1] == MakeHandle(2));
    EXPECT_TRUE(result.failed[2] == MakeHandle(3));
}
