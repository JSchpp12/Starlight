#include <gtest/gtest.h>

#include <starlight/core/condition/ConditionStateReport.hpp>
#include <starlight/core/Exceptions.hpp>
#include <starlight/core/condition/ReadinessCondition.hpp>
#include <starlight/core/device/managers/Shader.hpp>
#include <starlight/internals/RecordingReadinessGate.hpp>

#include <chrono>
#include <future>
#include <vector>

namespace
{
star::Handle MakeHandle(uint32_t id = 1)
{
    return star::Handle{.type = 1, .id = id};
}

using ShaderSlot = star::core::device::manager::ResourceSlot<star::core::device::manager::ShaderRecord,
                                                              star::core::device::manager::ShaderResourceTypeName,
                                                              star::core::device::manager::ShaderRecord>;
} // namespace

static_assert(star::core::condition::PolledCondition<star::core::condition::ReadinessCondition>);

TEST(ReadinessCondition, EmptyConditionIsReady)
{
    EXPECT_EQ(star::core::condition::ReadinessCondition{}.waitForReady(),
              star::core::condition::ConditionState::Ready);
    EXPECT_EQ(star::core::condition::ReadinessCondition{}.waitForReady(std::chrono::milliseconds(1)),
              star::core::condition::ConditionState::Ready);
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
    star::core::condition::ReadinessCondition condition{handle, star::core::condition::PipelineReadiness{}};

    EXPECT_EQ(condition.check(), star::core::condition::ConditionState::Failed);
    EXPECT_EQ(condition.waitForReady(std::chrono::milliseconds(1)),
              star::core::condition::ConditionState::Failed);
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

TEST(RecordingReadinessGate, WaitForReadyFailsFastWhenConditionFailed)
{
    const auto handle = MakeHandle(11);
    star::RecordingReadinessGate container;
    container.insert(star::core::condition::ReadinessCondition{handle, star::core::condition::ImageReadiness{}},
                     star::core::condition::ConditionPolicy{});

    const auto start = std::chrono::steady_clock::now();
    const auto result = container.evaluate();
    const auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_EQ(result.failedCount, 1u);
    EXPECT_TRUE(result.failed[0] == handle);
    EXPECT_TRUE(container.empty());
    EXPECT_LT(elapsed, std::chrono::milliseconds(50));
}

TEST(RecordingReadinessGate, WaitForReadyAcceptsEmptyCondition)
{
    star::RecordingReadinessGate container;
    container.insert(star::core::condition::ReadinessCondition{}, star::core::condition::ConditionPolicy{});

    const auto result = container.evaluate();
    EXPECT_TRUE(result.isReady());
    EXPECT_TRUE(container.empty());
}

TEST(RecordingReadinessGate, RecordAnywayAndRetryNextFrameIgnoresFailure)
{
    const auto handle = MakeHandle(13);
    star::RecordingReadinessGate container;
    container.insert(star::core::condition::ReadinessCondition{handle, star::core::condition::ImageReadiness{}},
                     star::core::condition::ConditionPolicy{
                         .pending = star::core::condition::PendingPolicy::RecordAnywayAndRetryNextFrame});

    const auto result = container.evaluate();
    EXPECT_TRUE(result.isReady());
    EXPECT_EQ(result.failedCount, 0u);
    EXPECT_EQ(result.pendingCount, 0u);
    EXPECT_TRUE(container.empty());
}

TEST(ReadinessCondition, ShaderReadinessIsPendingWhileCompiling)
{
    star::core::device::manager::Shader shaderManager;
    auto promise = std::promise<star::job::tasks::compile_shader::CompileResult>{};

    star::core::device::manager::ShaderRecord record;
    record.compiled.emplace(star::core::device::manager::ShaderCompileFuture{promise.get_future()});
    const auto handle = shaderManager.getRecords().insert(ShaderSlot{std::move(record)});

    const star::core::condition::ShaderReadiness readiness{&shaderManager};
    EXPECT_EQ(readiness.check(handle), star::core::condition::ConditionState::Pending);
}

TEST(RecordingReadinessGate, RecordAnywayAndRetryKeepsPendingCondition)
{
    star::core::device::manager::Shader shaderManager;
    auto promise = std::promise<star::job::tasks::compile_shader::CompileResult>{};
    star::core::device::manager::ShaderRecord record;
    record.compiled.emplace(star::core::device::manager::ShaderCompileFuture{promise.get_future()});
    const auto handle = shaderManager.getRecords().insert(ShaderSlot{std::move(record)});

    star::RecordingReadinessGate container;
    container.insert(
        star::core::condition::ReadinessCondition{handle, star::core::condition::ShaderReadiness{&shaderManager}},
        star::core::condition::ConditionPolicy{
            .pending = star::core::condition::PendingPolicy::RecordAnywayAndRetryNextFrame});

    const auto first = container.evaluate();
    EXPECT_TRUE(first.isReady());
    EXPECT_FALSE(container.empty());

    const auto second = container.evaluate();
    EXPECT_TRUE(second.isReady());
    EXPECT_FALSE(container.empty());
}

TEST(RecordingReadinessGate, FailurePolicyErrorThrows)
{
    const auto handle = MakeHandle(14);
    star::RecordingReadinessGate container;
    container.insert(star::core::condition::ReadinessCondition{handle, star::core::condition::ImageReadiness{}},
                     star::core::condition::ConditionPolicy{.failure = star::core::condition::FailurePolicy::Error});

    EXPECT_THROW(container.evaluate(), star::core::RuntimeError);
}

TEST(ReadinessCondition, WaitForReadyTimesOutOnPendingShader)
{
    star::core::device::manager::Shader shaderManager;
    auto promise = std::promise<star::job::tasks::compile_shader::CompileResult>{};
    star::core::device::manager::ShaderRecord record;
    record.compiled.emplace(star::core::device::manager::ShaderCompileFuture{promise.get_future()});
    const auto handle = shaderManager.getRecords().insert(ShaderSlot{std::move(record)});

    star::core::condition::ReadinessCondition condition{
        handle, star::core::condition::ShaderReadiness{&shaderManager}};

    EXPECT_EQ(condition.waitForReady(std::chrono::milliseconds(1)),
              star::core::condition::ConditionState::Pending);
}
