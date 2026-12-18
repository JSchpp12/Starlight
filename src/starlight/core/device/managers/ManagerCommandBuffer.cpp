#include "device/managers/ManagerCommandBuffer.hpp"

#include "core/Exceptions.hpp"
#include "core/helper/queue/QueueHelpers.hpp"
#include "core/logging/LoggingFactory.hpp"

#include <absl/container/flat_hash_map.h>

#include <exception>
#include <set>
#include <star_common/EventBus.hpp>
#include <star_common/HandleTypeRegistry.hpp>

std::stack<star::Handle> star::core::device::manager::ManagerCommandBuffer::m_dynamicBuffersToSubmit =
    std::stack<star::Handle>();

star::core::device::manager::ManagerCommandBuffer::ManagerCommandBuffer(
    StarDevice &device, core::device::manager::Queue &queueManager, uint8_t numFramesInFlight,
    const absl::flat_hash_map<star::Queue_Type, Handle> &queuesToUse, Semaphore *semaphoreManager)
    : m_numFramesInFlight(numFramesInFlight), m_buffers(device, numFramesInFlight), m_semaphoreManager(semaphoreManager)
{
    for (auto &ele : queuesToUse)
    {
        m_typeToQueueInfo.insert(std::pair<star::Queue_Type, Handle>(ele.first, ele.second));

        if (!m_inUseQueueInfo.contains(ele.second))
        {
            StarCommandPool pool{device.getVulkanDevice(),
                                 queueManager.get(ele.second)->queue.getParentQueueFamilyIndex(), true};

            m_inUseQueueInfo.insert(std::pair<Handle, InUseQueueInfo>(ele.second, InUseQueueInfo{std::move(pool)}));
        }
    }
}

void star::core::device::manager::ManagerCommandBuffer::cleanup(StarDevice &device)
{
    m_buffers.cleanup(device);

    std::set<StarCommandPool *> pools;
    for (auto &ele : m_inUseQueueInfo)
    {
        pools.insert(&ele.second.pool);
    }

    for (auto &pool : pools)
    {
        pool->cleanupRender(device.getVulkanDevice());
    }

    m_inUseQueueInfo.clear();
    m_typeToQueueInfo.clear();
}

void star::core::device::manager::ManagerCommandBuffer::init(core::device::manager::Queue &queueManager)
{
    // populate inUseQueueInfo
    for (auto &ele : m_inUseQueueInfo)
    {
        StarQueue &queue = queueManager.get(ele.first)->queue;
        ele.second.queue = &queue;
    }

    m_preparedQueues.clear();
    m_preparedQueues.insert(std::pair<star::Queue_Type, StarQueue *>(
        star::Queue_Type::Tgraphics, getInUseInfoForType(star::Queue_Type::Tgraphics)->queue));
    m_preparedQueues.insert(std::pair<star::Queue_Type, StarQueue *>(
        star::Queue_Type::Ttransfer, getInUseInfoForType(star::Queue_Type::Tgraphics)->queue));
    m_preparedQueues.insert(std::pair<star::Queue_Type, StarQueue *>(
        star::Queue_Type::Tcompute, getInUseInfoForType(star::Queue_Type::Tcompute)->queue));

    auto *info = getInUseInfoForType(star::Queue_Type::Tpresent);
    if (info != nullptr)
    {
        m_preparedQueues.insert(std::pair<star::Queue_Type, StarQueue *>(star::Queue_Type::Tpresent, info->queue));
    }
}

star::Handle star::core::device::manager::ManagerCommandBuffer::submit(StarDevice &device,
                                                                       const uint64_t &currentFrameIndex,
                                                                       Request request)
{
    // need to get a command pool for the type
    auto *target = selectQueueForType(request.type);
    if (target == nullptr)
    {
        STAR_THROW("Invalid type of queue requested from manager");
    }

    StarCommandPool *targetPool = &target->pool;

    assert(targetPool != nullptr);

    star::Handle newHandle =
        this->m_buffers.add(std::make_shared<CommandBufferContainer::CompleteRequest>(
                                request.recordBufferCallback,
                                std::make_unique<StarCommandBuffer>(
                                    device.getVulkanDevice(), this->m_numFramesInFlight, targetPool, request.type,
                                    !request.overrideBufferSubmissionCallback.has_value(), true),
                                request.type, request.recordOnce, request.waitStage, request.order,
                                request.beforeBufferSubmissionCallback, request.overrideBufferSubmissionCallback),
                            request.willBeSubmittedEachFrame, request.type, request.order,
                            static_cast<Command_Buffer_Order_Index>(request.orderIndex));

    if (request.type == Queue_Type::Tgraphics && request.order == Command_Buffer_Order::main_render_pass)
        this->m_mainGraphicsBufferHandle = std::make_unique<Handle>(newHandle);

    // todo: REMOVE THIS! OR move it to the update function
    if (request.recordOnce)
    {
        STAR_THROW("Single time recording is not supported. This feature is to be removed.");
    }
    return newHandle;
}

void star::core::device::manager::ManagerCommandBuffer::submitDynamicBuffer(Handle bufferHandle)
{
    ManagerCommandBuffer::m_dynamicBuffersToSubmit.push(bufferHandle);
}

star::CommandBufferContainer::CompleteRequest &star::core::device::manager::ManagerCommandBuffer::get(
    const Handle &handle)
{
    return m_buffers.get(handle);
}

star::CommandBufferContainer::CompleteRequest &star::core::device::manager::ManagerCommandBuffer::getDefault()
{
    assert(this->m_mainGraphicsBufferHandle);
    return this->m_buffers.get(*this->m_mainGraphicsBufferHandle);
}

vk::Semaphore star::core::device::manager::ManagerCommandBuffer::update(StarDevice &device,
                                                                        const common::FrameTracker &frameTracker)
{
    handleDynamicBufferRequests();

    assert(m_semaphoreManager != nullptr && "ManagerCommandBuffer requires the semaphore manager");
    m_buffers.prepRender(*m_semaphoreManager);

    const vk::Semaphore result =
        submitCommandBuffers(device, frameTracker, frameTracker.getCurrent().getGlobalFrameCounter());

    return result;
}

vk::Semaphore star::core::device::manager::ManagerCommandBuffer::submitCommandBuffers(
    StarDevice &device, const common::FrameTracker &frameTracker, const uint64_t &currentFrameIndex)
{
    // determine the order of m_buffers to execute
    assert(this->m_mainGraphicsBufferHandle && "No main graphics buffer set -- not a valid rendering setup");

    // submit before
    const vk::Semaphore beforeSemaphore = this->m_buffers.submitGroupWhenReady(
        device, Command_Buffer_Order::before_render_pass, frameTracker, currentFrameIndex, m_preparedQueues);

    // need to submit each group of m_buffers depending on the queue family they are in
    CommandBufferContainer::CompleteRequest &mainGraphicsBuffer =
        this->m_buffers.get(*this->m_mainGraphicsBufferHandle);

    const auto waitResults = mainGraphicsBuffer.runCPURecordingWaits();
    const bool recordingReady = waitResults.isReady();
    if (mainGraphicsBuffer.beforeBufferSubmissionCallback.has_value())
        mainGraphicsBuffer.beforeBufferSubmissionCallback.value()(frameTracker.getCurrent().getFrameInFlightIndex());

    if (!mainGraphicsBuffer.recordOnce)
    {
        if (recordingReady)
            mainGraphicsBuffer.recordBufferCallback(*mainGraphicsBuffer.commandBuffer, frameTracker, currentFrameIndex);
        else
            mainGraphicsBuffer.recordEmpty(static_cast<uint8_t>(frameTracker.getCurrent().getFrameInFlightIndex()));
    }

    auto mainGraphicsSemaphore =
        mainGraphicsBuffer.submitCommandBuffer(device, frameTracker, m_preparedQueues, beforeSemaphore);

    assert(mainGraphicsSemaphore && "The main graphics complete semaphore is not valid. This might happen if the "
                                    "override function does not return a valid semaphore");

    {
        const auto frameWaitResult = m_beforeFinalizationWaits.evaluate();
        if (frameWaitResult.hasFailed())
        {
            std::ostringstream oss;
            oss << "Failed to wait properly for some wait conditions set before a command buffer should be "
                   "recorded. The following are the failed handles: ";

            for (std::size_t i = 0; i < frameWaitResult.failedCount; ++i)
            {
                if (i != 0)
                    oss << ", ";
                oss << frameWaitResult.failed[i].id;
            }

            core::logging::error(oss.str());
        }
    }

    const vk::Semaphore finalSubmissionSemaphores =
        this->m_buffers.submitGroupWhenReady(device, Command_Buffer_Order::end_of_frame, frameTracker,
                                             currentFrameIndex, m_preparedQueues, mainGraphicsSemaphore);

    if (finalSubmissionSemaphores != VK_NULL_HANDLE)
    {
        return finalSubmissionSemaphores;
    }
    return mainGraphicsSemaphore;
}

void star::core::device::manager::ManagerCommandBuffer::handleDynamicBufferRequests()
{
    while (!ManagerCommandBuffer::m_dynamicBuffersToSubmit.empty())
    {
        Handle dynamicBufferRequest = ManagerCommandBuffer::m_dynamicBuffersToSubmit.top();

        this->m_buffers.setToSubmitThisBuffer(dynamicBufferRequest);

        ManagerCommandBuffer::m_dynamicBuffersToSubmit.pop();
    }
}

namespace star::core::device::manager
{
const ManagerCommandBuffer::InUseQueueInfo *ManagerCommandBuffer::getInUseInfoForType(star::Queue_Type type)
{
    return selectQueueForType(type);
}

ManagerCommandBuffer::InUseQueueInfo *ManagerCommandBuffer::selectQueueForType(star::Queue_Type type)
{
    Handle *target = &m_typeToQueueInfo.at(type);
    if (target != nullptr)
    {
        return &m_inUseQueueInfo.at(*target);
    }

    return nullptr;
}
} // namespace star::core::device::manager
