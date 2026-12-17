#include "starlight/internals/CommandBufferContainer.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/device/managers/Buffer.hpp"
#include "core/device/managers/Image.hpp"
#include "core/graphics/GPUWorkSyncInfo.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"

#include <absl/container/flat_hash_map.h>

#include <span>
#include <string>
#include <utility>

star::CommandBufferContainer::CommandBufferContainer(core::device::StarDevice &device, const uint8_t &numImagesInFlight)
    : m_bufferGroupsWithSubOrders({std::make_pair(star::Command_Buffer_Order::before_render_pass, std::vector<Handle>(5)),
                                 std::make_pair(star::Command_Buffer_Order::main_render_pass, std::vector<Handle>(5)),
                                 std::make_pair(star::Command_Buffer_Order::after_render_pass, std::vector<Handle>(5)),
                                 std::make_pair(star::Command_Buffer_Order::end_of_frame, std::vector<Handle>(5)),
                                 std::make_pair(star::Command_Buffer_Order::presentation, std::vector<Handle>(1))})
{
}

star::CommandBufferContainer::CompleteRequest::CompleteRequest(
    std::function<void(StarCommandBuffer &, const common::FrameTracker &, const uint64_t &)> recordBufferCallback,
    std::unique_ptr<StarCommandBuffer> commandBuffer, const Queue_Type &type, const bool &recordOnce,
    const vk::PipelineStageFlags &waitStage, const Command_Buffer_Order &order,
    std::optional<std::function<void(const int &)>> beforeSubmissionCallback,
    std::optional<StarCommandBuffer::SubmissionOverride> overrideBufferSubmissionCallback)
    : recordBufferCallback(recordBufferCallback), commandBuffer(std::move(commandBuffer)), type(type),
      recordOnce(recordOnce), waitStage(waitStage), order(order),
      beforeBufferSubmissionCallback(beforeSubmissionCallback),
      overrideBufferSubmissionCallback(overrideBufferSubmissionCallback) {};

void star::CommandBufferContainer::prepRender(core::device::manager::Semaphore &semaphoreManager)
{
    for (auto &buffer : m_allBuffers)
    {
        if (buffer != nullptr)
            buffer->oneTimeWaitSemaphoreInfo.prepRender(semaphoreManager);
    }
}

vk::Semaphore star::CommandBufferContainer::CompleteRequest::submitCommandBuffer(
    core::device::StarDevice &device, const common::FrameTracker &frameTracker,
    absl::flat_hash_map<star::Queue_Type, StarQueue *> &queues, vk::Semaphore beforeSemaphore)
{
    assert(!conditionsUnrun && "CPU recording conditions must run before the command buffer is submitted");

    if (overrideBufferSubmissionCallback.has_value())
    {
        StarQueue *queue{queues[commandBuffer->getType()]};
        assert(queue != nullptr);

        const auto waits = oneTimeWaitSemaphoreInfo.drain();
        const auto result =
            overrideBufferSubmissionCallback.value()(*commandBuffer, frameTracker, beforeSemaphore, waits, *queue);
        oneTimeWaitSemaphoreInfo.clearOutput();
        return result;
    }

    if (beforeSemaphore != VK_NULL_HANDLE)
        oneTimeWaitSemaphoreInfo.manual_add_data(StarCommandBuffer::Data{
            .semaphore = beforeSemaphore, .waitPoints = waitStage, .signaledValue = std::nullopt});

    const auto waits = oneTimeWaitSemaphoreInfo.drain();

    commandBuffer->submit(frameTracker.getCurrent().getFrameInFlightIndex(),
                          queues[commandBuffer->getType()]->getVulkanQueue(), waits);

    oneTimeWaitSemaphoreInfo.clearOutput();
    return commandBuffer->getCompleteSemaphores().at(frameTracker.getCurrent().getFrameInFlightIndex());
}

vk::Semaphore star::CommandBufferContainer::submitGroupWhenReady(
    core::device::StarDevice &device, const star::Command_Buffer_Order &order, const common::FrameTracker &frameTracker,
    const uint64_t &currentFrameIndex, absl::flat_hash_map<star::Queue_Type, StarQueue *> &queues,
    vk::Semaphore additionalWaitSemaphore)
{
    if (!this->m_subOrderSemaphoresUpToDate)
    {
        this->updateSemaphores();
        this->m_subOrderSemaphoresUpToDate = true;
    }

    // submit buffers which have a suborder first
    bool firstProcessed = false;
    const size_t lastGroupIndex = static_cast<size_t>(star::Command_Buffer_Order_Index::fifth) + 1;
    vk::Semaphore lastInGroup = VK_NULL_HANDLE;
    for (size_t i{1}; i < lastGroupIndex; i++)
    {
        if (!m_bufferGroupsWithSubOrders[order][i - 1].isInitialized())
        {
            continue;
        }

        if (shouldSubmitThisBuffer(m_bufferGroupsWithSubOrders[order][i - 1]))
        {
            CompleteRequest *buffer = this->m_allBuffers[m_bufferGroupsWithSubOrders[order][i - 1].getID()].get();

            if (buffer->beforeBufferSubmissionCallback.has_value())
                buffer->beforeBufferSubmissionCallback.value()(frameTracker.getCurrent().getFrameInFlightIndex());

            const auto waitResult = buffer->runCPURecordingWaits();

            // runCPURecordingWaits consults parked actions inside the pool evaluation, before this pass records: a
            // committed material binding is then written with the same recording. Handlers must not touch other
            // command-buffer groups from here; a rolled-back action abandons only this pass's own one-shot
            // definition.

            if (!buffer->recordOnce)
            {
                if (waitResult.isReady())
                    buffer->recordBufferCallback(*buffer->commandBuffer, frameTracker, currentFrameIndex);
                else
                    buffer->recordEmpty(static_cast<uint8_t>(frameTracker.getCurrent().getFrameInFlightIndex()));
            }

            vk::Semaphore result = VK_NULL_HANDLE;
            if (!firstProcessed)
            {
                result = buffer->submitCommandBuffer(device, frameTracker, queues, additionalWaitSemaphore);
                firstProcessed = true;
            }
            else
            {
                result = buffer->submitCommandBuffer(device, frameTracker, queues);
            }

            if (result != VK_NULL_HANDLE)
            {
                lastInGroup = result;
            }

            resetThisBufferStatus(m_bufferGroupsWithSubOrders[order][i - 1]);
        }
    }

    return lastInGroup;
}

star::Handle star::CommandBufferContainer::add(
    std::shared_ptr<star::CommandBufferContainer::CompleteRequest> newRequest, const bool &willBeSubmittedEachFrame,
    const star::Queue_Type &type, const star::Command_Buffer_Order &order,
    const star::Command_Buffer_Order_Index &subOrder)
{
    uint32_t count = 0;
    star::common::casts::SafeCast<size_t, uint32_t>(this->m_allBuffers.size(), count);

    star::Handle newHandle{.type = common::HandleTypeRegistry::instance().getTypeGuaranteedExist(
                               common::special_types::CommandBufferTypeName),
                           .id = count};
    const int bufferIndex = this->m_allBuffers.size();

    this->m_allBuffers.push_back(std::move(newRequest));
    this->m_bufferSubmissionStatus.push_back(willBeSubmittedEachFrame ? 2 : 0);

    assert(subOrder != 0 && "This should never happen");
    this->m_subOrderSemaphoresUpToDate = false;
    this->m_bufferGroupsWithSubOrders[order][static_cast<int>(subOrder) - 1] = newHandle;

    return newHandle;
}

void star::CommandBufferContainer::cleanup(core::device::StarDevice &device)
{
    for (auto &request : this->m_allBuffers)
    {
        request->commandBuffer->cleanupRender(device.getVulkanDevice());
    }
}

star::setup::RenderResourceSetup::DefinitionId star::CommandBufferContainer::CompleteRequest::add(
    setup::RenderResourceSetup::ResourcePrepDefinition definition)
{
    return renderResourceSetup.add(std::move(definition));
}

void star::CommandBufferContainer::CompleteRequest::abandon(setup::RenderResourceSetup::DefinitionId id,
                                                            const core::graphics::SemaphoreSyncPoint &gate)
{
    renderResourceSetup.abandon(id, gate);
}

star::core::condition::ConditionStateReport star::CommandBufferContainer::CompleteRequest::runCPURecordingWaits()
{
    conditionsUnrun = false;

    star::core::condition::ConditionStateReport result = passConditions.evaluate();
    result.merge(preRecordActions.runAll());

    // A failed transfer host-signals its allocated timeline value, so the GPU wait stays valid; the pass still
    // submits an empty recording so group semaphores stay valid.
    if (result.hasFailed())
    {
        std::string failedList;
        for (std::size_t i = 0; i < result.failedCount; ++i)
        {
            if (i != 0)
                failedList += ", ";
            failedList += "type=" + std::to_string(result.failed[i].getType()) +
                          " id=" + std::to_string(result.failed[i].getID());
        }

        core::logging::error("CPU recording readiness failed for a transfer resource; skipping this pass's recording "
                             "(first ",
                             result.failedCount, " of up to ", star::core::condition::k_MaxReportedFailures,
                             " failed: ", failedList, ")");
    }

    return result;
}

void star::CommandBufferContainer::CompleteRequest::recordEmpty(uint8_t frameInFlightIndex)
{
    commandBuffer->begin(static_cast<int>(frameInFlightIndex));
    commandBuffer->buffer(frameInFlightIndex).end();
}

bool star::CommandBufferContainer::CompleteRequest::isDone() const
{
    return renderResourceSetup.isDone();
}

bool star::CommandBufferContainer::CompleteRequest::hasWork() const
{
    return renderResourceSetup.hasWork();
}

void star::CommandBufferContainer::CompleteRequest::recordSetup(vk::CommandBuffer commandBuffer,
                                                                const core::graphics::SemaphoreSyncPoint &recordingGate)
{
    renderResourceSetup.record(commandBuffer, recordingGate);
}

void star::CommandBufferContainer::CompleteRequest::pollSetupReleases(core::device::DeviceContext &context)
{
    renderResourceSetup.pollReleases(context);
}

void star::CommandBufferContainer::CompleteRequest::cleanupSetup(core::device::DeviceContext &context)
{
    renderResourceSetup.cleanupRender(context);
}

star::CommandBufferContainer::CompleteRequest::~CompleteRequest()
{
    if (renderResourceSetup.hasWork())
    {
        core::logging::warning(
            "CompleteRequest destroyed with one-shot setup still pending; a phase cleanup was missed");
    }
}

bool star::CommandBufferContainer::shouldSubmitThisBuffer(const Handle &buffer)
{
    assert(buffer.getID() < this->m_allBuffers.size() && "Requested index does not exist");

    return this->m_bufferSubmissionStatus[buffer.getID()] & 1 || this->m_bufferSubmissionStatus[buffer.getID()] & 2;
}

void star::CommandBufferContainer::resetThisBufferStatus(const Handle &buffer)
{
    assert(buffer.getID() < this->m_allBuffers.size() && "Requested index does not exist");

    if (this->m_bufferSubmissionStatus[buffer.getID()] & 1)
        this->m_bufferSubmissionStatus[buffer.getID()] = 0;
}

void star::CommandBufferContainer::setToSubmitThisBuffer(const Handle &buffer)
{
    assert(buffer.getID() < this->m_allBuffers.size() && "Requested index does not exist");

    this->m_bufferSubmissionStatus[buffer.getID()] = 1;
}

star::CommandBufferContainer::CompleteRequest &star::CommandBufferContainer::get(const star::Handle &bufferHandle)
{
    assert(bufferHandle.getID() < this->m_allBuffers.size() && "Requested index does not exist");

    return *this->m_allBuffers[bufferHandle.getID()];
}

void star::CommandBufferContainer::updateSemaphores()
{
    for (int i = star::Command_Buffer_Order::before_render_pass; i != Command_Buffer_Order::end_of_frame; i++)
    {
        if (this->m_bufferGroupsWithSubOrders[static_cast<Command_Buffer_Order>(i)][0].isInitialized())
        {
            for (size_t j{0}; j < m_bufferGroupsWithSubOrders[static_cast<Command_Buffer_Order>(i)].size() - 1; j++)
            {
                auto &currentBuffer =
                    m_allBuffers[m_bufferGroupsWithSubOrders[static_cast<Command_Buffer_Order>(i)][j].getID()];
                const size_t nextIndex = j + 1;
                const auto &nextBufferHandle =
                    m_bufferGroupsWithSubOrders[static_cast<Command_Buffer_Order>(i)][nextIndex];

                if (nextIndex < m_bufferGroupsWithSubOrders.size() && nextBufferHandle.isInitialized())
                {
                    auto *nextBuffer = m_allBuffers[nextBufferHandle.getID()].get();
                    nextBuffer->commandBuffer->waitFor(currentBuffer->commandBuffer->getCompleteSemaphores(),
                                                       nextBuffer->waitStage);
                }
                else
                {
                    continue;
                }
            }
        }
    }
}