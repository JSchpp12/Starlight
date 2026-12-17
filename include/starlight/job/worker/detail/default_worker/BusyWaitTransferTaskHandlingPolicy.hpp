#pragma once

#include "StarCommandBuffer.hpp"
#include "StarCommandPool.hpp"
#include "job/TaskContainer.hpp"
#include "job/TransferWorker.hpp"
#include "job/complete_tasks/CompleteTask.hpp"
#include "job/tasks/TransferTask.hpp"
#include "logging/LoggingFactory.hpp"

#include <boost/atomic/atomic.hpp>
#include <boost/thread.hpp>

#include <cstdint>
#include <queue>
#include <sstream>
#include <string_view>
#include <variant>

namespace star::job::worker::default_worker
{
template <size_t TQueueSize> class BusyWaitTransferTaskHandlingPolicy
{
  public:
    void setTaskTypeTag(uint16_t taskTypeTag) noexcept
    {
        m_taskTypeTag = taskTypeTag;
    }

    uint16_t getTaskTypeTag() const noexcept
    {
        return m_taskTypeTag;
    }

    using TransferTask = job::tasks::transfer::TransferTask;
    using TransferPayload = job::tasks::transfer::TransferPayload;

    BusyWaitTransferTaskHandlingPolicy(bool waitForWorkToFinishBeforeExiting, core::device::StarDevice &device,
                                       StarQueue queue, const std::vector<uint32_t> &allTransferQueueFamilyIndicesInUse)
        : m_waitForWorkToFinishBeforeExiting(waitForWorkToFinishBeforeExiting), m_device(device), m_queue(queue),
          m_allTransferQueueFamilyIndicesInUse(allTransferQueueFamilyIndicesInUse),
          m_shouldRun(std::make_shared<boost::atomic<bool>>())
    {
    }

    BusyWaitTransferTaskHandlingPolicy(const BusyWaitTransferTaskHandlingPolicy &&) = delete;
    BusyWaitTransferTaskHandlingPolicy &operator=(const BusyWaitTransferTaskHandlingPolicy &&) = delete;
    BusyWaitTransferTaskHandlingPolicy(BusyWaitTransferTaskHandlingPolicy &&other) = default;
    BusyWaitTransferTaskHandlingPolicy &operator=(BusyWaitTransferTaskHandlingPolicy &&other) = default;

    ~BusyWaitTransferTaskHandlingPolicy()
    {
        if (m_thread.joinable())
        {
            stopThread();
        }
    }

    void init(std::string workerName, TaskContainer<complete_tasks::CompleteTask, 128> *completeMessages)
    {
        m_workerName = std::move(workerName);
        m_completeMessages = completeMessages;

        startThread();
    }

    void queueTask(void *task)
    {
        if (!m_thread.joinable())
            STAR_THROW("Attempted to queue task for transfer worker which has stopped or is not running");

        TransferTask *typedTask = static_cast<TransferTask *>(task);
        TransferPayload &payload = *static_cast<TransferPayload *>(typedTask->getPayload());

        if (payload.priority == job::tasks::transfer::TransferPriority::High)
            m_highPriorityTasks->queueTaskBlocking(std::move(*typedTask));
        else
            m_standardTasks->queueTaskBlocking(std::move(*typedTask));
    }

    bool isTaskQueueFull(const void *task) const noexcept
    {
        if (!m_thread.joinable())
        {
            star::core::logging::warning(
                "Attempted to get queue information for worker which has stopped or is not running");
            return true;
        }

        const TransferTask *typedTask = static_cast<const TransferTask *>(task);
        const TransferPayload &payload = *static_cast<const TransferPayload *>(typedTask->getPayload());

        if (payload.priority == job::tasks::transfer::TransferPriority::High)
            return m_highPriorityTasks->isFull();
        else
            return m_standardTasks->isFull();
    }

    void cleanup()
    {
        stopThread();
    }

  protected:
    bool m_waitForWorkToFinishBeforeExiting = false;
    core::device::StarDevice &m_device;
    StarQueue m_queue;
    std::vector<uint32_t> m_allTransferQueueFamilyIndicesInUse;

    std::shared_ptr<boost::atomic<bool>> m_shouldRun = nullptr;
    std::shared_ptr<job::TaskContainer<TransferTask, TQueueSize>> m_highPriorityTasks = nullptr;
    std::shared_ptr<job::TaskContainer<TransferTask, TQueueSize>> m_standardTasks = nullptr;
    TaskContainer<complete_tasks::CompleteTask, 128> *m_completeMessages = nullptr;
    boost::thread m_thread;
    std::string m_workerName;
    uint16_t m_taskTypeTag{0};

    std::shared_ptr<StarCommandPool> m_commandPool = nullptr;
    std::queue<std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo>> m_processRequestInfos;

    void startThread()
    {
        m_shouldRun->store(true);
        m_highPriorityTasks = std::make_shared<job::TaskContainer<TransferTask, TQueueSize>>();
        m_standardTasks = std::make_shared<job::TaskContainer<TransferTask, TQueueSize>>();
        m_thread = boost::thread(
            [this, highPriority = m_highPriorityTasks, standard = m_standardTasks]() { threadFunction(); });
    }

    void stopThread()
    {
        m_shouldRun->store(false);
        if (m_thread.joinable())
            m_thread.join();
    }

    void wait()
    {
        boost::this_thread::yield();
    }

    void threadFunction()
    {
        logStart(m_workerName);

        auto device = m_device.getVulkanDevice();

        m_commandPool = std::make_shared<StarCommandPool>(device, m_queue.getParentQueueFamilyIndex(), true);

        for (int i = 0; i < 10; i++)
        {
            m_processRequestInfos.push(std::make_unique<job::TransferManagerThread::ProcessRequestInfo>(
                m_commandPool, std::make_unique<StarCommandBuffer>(device, 1, m_commandPool.get(),
                                                                   star::Queue_Type::Ttransfer, true, false)));
        }

        while (true)
        {
            std::optional<TransferTask> task = m_highPriorityTasks->getQueuedTask();

            if (!task.has_value())
                task = m_standardTasks->getQueuedTask();

            if (task.has_value())
            {
                TransferPayload &payload = *static_cast<TransferPayload *>(task.value().getPayload());

                assert(payload.request && "Transfer task payload must contain a request envelope");
                processRequest(*payload.request, m_device);

                auto message = task.value().getCompleteMessage();
                if (message.has_value())
                {
                    m_completeMessages->queueTask(std::move(message.value()));
                }
            }
            else
            {
                // Free staging buffers whose transfer fence has already signaled. Force draining early in case more
                // re-use does not happen
                CheckForCleanups(device, m_processRequestInfos);
                wait();
            }

            if (!m_shouldRun->load())
            {
                if (!m_waitForWorkToFinishBeforeExiting || (m_highPriorityTasks->empty() && m_standardTasks->empty()))
                {
                    break;
                }
            }
        }

        while (!m_processRequestInfos.empty())
        {
            std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo> workingInfo =
                std::move(m_processRequestInfos.front());
            m_processRequestInfos.pop();

            if (!workingInfo->isMarkedAsAvailable())
            {
                workingInfo->commandBuffer->wait(0);
                workingInfo->markAsAvailable(device);
            }
        }

        CheckForCleanups(device, m_processRequestInfos);

        m_commandPool->cleanupRender(device);

        logStop(m_workerName);
    }

    void processRequest(job::TransferManagerThread::InterThreadRequest &request, core::device::StarDevice &device)
    {
        std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo> workingInfo =
            std::move(m_processRequestInfos.front());
        m_processRequestInfos.pop();

        workingInfo->submitted = false;

        auto vkDevice = device.getVulkanDevice();

        EnsureInfoReady(vkDevice, *workingInfo);

        try
        {
            if (auto *bufferData = std::get_if<job::TransferManagerThread::BufferTransferData>(&request.data))
            {
                assert(bufferData->request && "Buffer request must contain a request");

                bufferData->request->prep();

                job::TransferManagerThread::CreateBuffer(device, m_queue, m_device.getPhysicalDevice().getProperties(),
                                                         m_allTransferQueueFamilyIndicesInUse, *workingInfo,
                                                         *bufferData, request.gpuDoneNotificationToMain,
                                                         request.workWaitOn, request.workSignalWhenDone);
            }
            else if (auto *textureData = std::get_if<job::TransferManagerThread::TextureTransferData>(&request.data))
            {
                // Textures are published through the request's image-manager slot; there is no record pointer.
                assert(textureData->request && "Texture request must contain a request");

                textureData->request->prep();

                core::logging::debug("Creating texture: ", textureData->request->getDebugDescription());

                job::TransferManagerThread::CreateTexture(device, m_queue, m_device.getPhysicalDevice().getProperties(),
                                                          m_allTransferQueueFamilyIndicesInUse, *workingInfo,
                                                          *textureData, request.gpuDoneNotificationToMain,
                                                          request.workWaitOn, request.workSignalWhenDone);
            }
        }
        catch (const std::exception &e)
        {
            // Fail soft: publish the reason into whatever promises the request owns so consumers receive a blank
            // resource instead of a broken promise, then let the worker keep running.
            core::logging::warning("Transfer worker failed: ", e.what());

            const bool submitted = workingInfo->submitted;

            // The command buffer may have been begun and never submitted; restore it so this pool slot is reusable.
            workingInfo->commandBuffer->abandonRecording(0, submitted);

            // A submission that never reached the queue will never signal its timeline value. Signal it here so later
            // transfers chained on that value are not blocked.
            if (!submitted)
                job::TransferManagerThread::SignalFailedSubmission(m_device, m_queue, request.workSignalWhenDone);

            job::TransferManagerThread::PublishFailure(request, core::ResourceCreationError{e.what()});
        }
        catch (...)
        {
            core::logging::warning("Transfer worker failed with a non-standard exception");

            const bool submitted = workingInfo->submitted;

            workingInfo->commandBuffer->abandonRecording(0, submitted);

            if (!submitted)
                job::TransferManagerThread::SignalFailedSubmission(m_device, m_queue, request.workSignalWhenDone);

            job::TransferManagerThread::PublishFailure(
                request, core::ResourceCreationError{"non-standard transfer worker exception"});
        }

        m_processRequestInfos.push(std::move(workingInfo));

        if (request.gpuDoneNotificationToMain != nullptr)
        {
            request.gpuDoneNotificationToMain->store(true);
            request.gpuDoneNotificationToMain->notify_all();
        }
    }

    static void EnsureInfoReady(vk::Device device, job::TransferManagerThread::ProcessRequestInfo &info)
    {
        if (!info.isMarkedAsAvailable())
        {
            info.commandBuffer->begin(0);
            info.markAsAvailable(device);
        }
        else
        {
            info.commandBuffer->begin(0);
        }
    }

    static void CheckForCleanups(
        vk::Device device, std::queue<std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo>> &processingInfos)
    {
        std::queue<std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo>> readyInfos;
        std::queue<std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo>> notReadyInfos;

        while (!processingInfos.empty())
        {
            std::unique_ptr<job::TransferManagerThread::ProcessRequestInfo> workingInfo =
                std::move(processingInfos.front());
            processingInfos.pop();

            if (!workingInfo->isMarkedAsAvailable() && workingInfo->commandBuffer->isFenceReady(0))
            {
                workingInfo->markAsAvailable(device);
                readyInfos.push(std::move(workingInfo));
            }
            else
            {
                notReadyInfos.push(std::move(workingInfo));
            }
        }

        while (!readyInfos.empty())
        {
            processingInfos.push(std::move(readyInfos.front()));
            readyInfos.pop();
        }

        while (!notReadyInfos.empty())
        {
            processingInfos.push(std::move(notReadyInfos.front()));
            notReadyInfos.pop();
        }
    }

    static void writeLog(std::string_view workerName, boost::log::trivial::severity_level level, std::string message)
    {
        std::ostringstream oss;
        oss << workerName << " - " << message;

        core::logging::log(std::move(level), oss.str());
    }

    static void logStart(std::string_view workerName)
    {
        writeLog(workerName, boost::log::trivial::info, "Beginning Work");
    }

    static void logStop(std::string_view workerName)
    {
        writeLog(workerName, boost::log::trivial::info, "Exiting");
    }
};
} // namespace star::job::worker::default_worker
