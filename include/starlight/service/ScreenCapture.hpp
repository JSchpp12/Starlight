#pragma once

#include "core/WorkerPool.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "detail/screen_capture/CalleeRenderDependencies.hpp"
#include "detail/screen_capture/Common.hpp"
#include "detail/screen_capture/CopyPlan.hpp"
#include "detail/screen_capture/DeviceInfo.hpp"
#include "detail/screen_capture/GPUSynchronizationInfo.hpp"
#include "detail/screen_capture/PerExtentResources.hpp"
#include "event/TriggerScreenshot.hpp"
#include "job/tasks/WriteImageToDisk.hpp"
#include "logging/LoggingFactory.hpp"
#include "policy/command/ListenForGetScreenCaptureSyncInfo.hpp"
#include "service/InitParameters.hpp"
#include "starlight/command/command_order/DeclareDependency.hpp"
#include "starlight/command/frames/GetFrameTracker.hpp"
#include "starlight/core/waiter/sync_renderer/Factory.hpp"
#include "starlight/job/worker/DefaultWorker.hpp"
#include "starlight/job/worker/detail/default_worker/SleepWaitTaskHandlingPolicy.hpp"
#include "wrappers/graphics/StarTextures/Texture.hpp"

#include <star_common/Handle.hpp>

#include <concepts>

namespace star::service
{

template <typename TCopyPolicy>
concept CopyPolicyLike = requires(TCopyPolicy c, detail::screen_capture::DeviceInfo &deviceInfo,
                                  detail::screen_capture::CopyPlan &copyPlan, const Handle &calleeHandle) {
    { c.init(deviceInfo) } -> std::same_as<void>;
    { c.triggerSubmission(copyPlan) } -> std::same_as<detail::screen_capture::GPUSynchronizationInfo>;
    { c.getCommandBuffer() } -> std::same_as<const star::Handle &>;
};

template <typename TWorkerControllerPolicy>
concept WorkerPolicyLike =
    requires(TWorkerControllerPolicy c, star::job::tasks::write_image_to_disk::WriteImageTask task) {
        { c.addWriteTask(std::move(task)) } -> std::same_as<void>;
    };

template <typename TCreateDependenciesPolicy>
concept CreateDepsPolicyLike =
    requires(TCreateDependenciesPolicy c, detail::screen_capture::DeviceInfo &deviceInfo,
             StarTextures::Texture targetTexture, const Handle &commandBufferContainingTarget,
             vk::Semaphore targetTextureReadySemaphore) {
        {
            c.create(deviceInfo, targetTexture, commandBufferContainingTarget, targetTextureReadySemaphore)
        } -> std::same_as<detail::screen_capture::CalleeRenderDependencies>;
    };
/**
 * @brief only works with image attached to swap chain --> limitation caused by frame in flight tracking.
 * Using the targetImageIndex means that the copy will create num of dependencies matching the number of frames used in
 * the swapChain or the target finalization renderer. If some image is targeted from a smaller value of frame in
 * flight, such as an offscreen renderer which only has a number of images matching the num of frames in flight there
 * might be some bugs
 *
 * @tparam TWorkerControllerPolicy
 * @tparam TCreateDependenciesPolicy
 * @tparam TCopyPolicy
 */
template <WorkerPolicyLike TWorkerControllerPolicy, typename TCreateDependenciesPolicy, CopyPolicyLike TCopyPolicy>
class ScreenCapture
{
  public:
    ScreenCapture(TWorkerControllerPolicy workerPolicy, TCreateDependenciesPolicy createDependenciesPolicy,
                  TCopyPolicy copyPolicy, uint32_t workerCount)
        : m_getSync(*this), m_workerPolicy(std::move(workerPolicy)),
          m_createDependenciesPolicy(std::move(createDependenciesPolicy)), m_copyPolicy(std::move(copyPolicy)),
          m_calleeDependencyTracker(star::service::detail::screen_capture::common::ScreenCaptureServiceCalleeTypeName,
                                    5),
          m_numWorkers(workerCount)
    {
    }
    ScreenCapture(const ScreenCapture &) = delete;
    ScreenCapture &operator=(const ScreenCapture &) = delete;
    ScreenCapture(ScreenCapture &&other) noexcept
        : m_getSync(*this), m_workerPolicy(std::move(other.m_workerPolicy)),
          m_createDependenciesPolicy(std::move(other.m_createDependenciesPolicy)),
          m_copyPolicy(std::move(other.m_copyPolicy)),
          m_calleeDependencyTracker(std::move(other.m_calleeDependencyTracker)),
          m_subscriberHandle(std::move(other.m_subscriberHandle)),
          m_resourceContainer(std::move(other.m_resourceContainer)), m_deviceInfo(std::move(other.m_deviceInfo)),
          m_numWorkers(other.m_numWorkers)
    {
        if (m_deviceInfo.cmdBus != nullptr)
        {
            other.m_getSync.cleanup(*m_deviceInfo.cmdBus);
            m_getSync.init(*m_deviceInfo.cmdBus);
        }
    }
    ScreenCapture &operator=(ScreenCapture &&other) noexcept
    {
        if (this != &other)
        {
            m_workerPolicy = std::move(other.m_workerPolicy);
            m_createDependenciesPolicy = std::move(other.m_createDependenciesPolicy);
            m_copyPolicy = std::move(other.m_copyPolicy);
            m_calleeDependencyTracker = std::move(other.m_calleeDependencyTracker);
            m_subscriberHandle = std::move(other.m_subscriberHandle);
            m_deviceInfo = std::move(other.m_deviceInfo);

            if (m_deviceInfo.cmdBus != nullptr)
            {
                other.cleanupDependencies(*m_deviceInfo.cmdBus);
                m_getSync.init(*m_deviceInfo.cmdBus);
            }
        }
        return *this;
    }
    ~ScreenCapture() = default;

    void negotiateWorkers(star::core::WorkerPool &pool, job::TaskManager &tm)
    {
        size_t numToCreate = 0;

        const size_t goal = m_numWorkers;
        {
            std::string msg = "Num workers for image capture: " + std::to_string(goal);
            star::core::logging::info(msg);
        }

        if (goal == 0)
        {
            STAR_THROW("No workers configured for image capture service");
        }

        for (size_t i{0}; i < goal; i++)
        {
            if (pool.allocateWorker())
            {
                numToCreate++;
            }
        }

        m_workerPolicy.init(registerWorkers(numToCreate, tm));
    }

    void init()
    {
        assert(m_deviceInfo.eventBus != nullptr);
        assert(m_deviceInfo.commandManager != nullptr);

        m_getSync.init(*m_deviceInfo.cmdBus);
        m_resourceContainer.init(&m_deviceInfo);

        m_copyPolicy.init(m_deviceInfo);
        auto cmdBuff = m_copyPolicy.getCommandBuffer();

        registerWithEventBus();
        initCommandBuffer();
    }

    void setInitParameters(InitParameters &params)
    {
        star::frames::GetFrameTracker ftCmd{};
        params.commandBus.submit(ftCmd);
        assert(ftCmd.getReply().get() != nullptr);

        m_deviceInfo =
            detail::screen_capture::DeviceInfo{.device = &params.device,
                                               .commandManager = &params.commandBufferManager,
                                               .eventBus = &params.eventBus,
                                               .semaphoreManager = params.graphicsManagers.semaphoreManager.get(),
                                               .queueManager = &params.graphicsManagers.queueManager,
                                               .taskManager = &params.taskManager,
                                               .flightTracker = ftCmd.getReply().get(),
                                               .cmdBus = &params.commandBus};
    }

    void shutdown()
    {
        assert(m_deviceInfo.device != nullptr && "Device must be valid");
        assert(m_deviceInfo.cmdBus != nullptr && "Command bus must be valid");

        m_getSync.cleanup(*m_deviceInfo.cmdBus);
        cleanupDependencies(*m_deviceInfo.device);
    }

    void onGetSyncInfo(command::GetScreenCaptureCommandBufferInfo &cmd)
    {
        cmd.getReply().set(command::get_sync_info::SyncInfo{&m_copyPolicy.getCommandBuffer()});
    }

  private:
    policy::ListenForGetScreenCaptureSyncInfo<
        ScreenCapture<TWorkerControllerPolicy, TCreateDependenciesPolicy, TCopyPolicy>>
        m_getSync;
    TWorkerControllerPolicy m_workerPolicy;
    TCreateDependenciesPolicy m_createDependenciesPolicy;
    TCopyPolicy m_copyPolicy;

    core::LinearHandleContainer<detail::screen_capture::CalleeRenderDependencies> m_calleeDependencyTracker;
    Handle m_subscriberHandle;
    detail::screen_capture::PerExtentResources m_resourceContainer;
    detail::screen_capture::DeviceInfo m_deviceInfo;
    uint32_t m_numWorkers;

    void registerNewDependencyPass(const Handle &copyCmdBuffer, const Handle &targetCmdBuffer) const noexcept
    {
        m_deviceInfo.cmdBus->submit(star::command_order::DeclareDependency{targetCmdBuffer, copyCmdBuffer});
    }

    std::vector<job::worker::Worker::WorkerConcept *> registerWorkers(const size_t &numToCreate, job::TaskManager &tm)
    {
        auto newWorkers = std::vector<job::worker::Worker::WorkerConcept *>(numToCreate);
        for (size_t i{0}; i < numToCreate; i++)
        {
            std::ostringstream oss;
            oss << "Image Writer_" << std::to_string(i);

            auto worker = tm.registerWorker(
                {job::worker::DefaultWorker{job::worker::default_worker::SleepWaitTaskHandlingPolicy<
                                                job::tasks::write_image_to_disk::WriteImageTask, 500>{true},
                                            oss.str()}},
                job::tasks::write_image_to_disk::WriteImageTypeName);

            auto *newWorker = tm.getWorker(worker);
            assert(newWorker != nullptr && "Worker was not properly created");

            newWorkers[i] = newWorker->getRawConcept();
        }

        return newWorkers;
    }

    void eventCallback(const star::common::IEvent &e, bool &keepAlive)
    {
        const auto &screenEvent = static_cast<const event::TriggerScreenshot &>(e);
        assert(m_deviceInfo.taskManager != nullptr && "Task manager must be initialized");

        if (!screenEvent.getCalleeRegistration().isInitialized())
        {
            // semaphore is handle...get from manager first
            vk::Semaphore calleeReadySemaphore{VK_NULL_HANDLE};
            uint64_t signalValue{0};
            if (screenEvent.getTargetTextureReadySemaphore())
            {
                const auto *record = m_deviceInfo.semaphoreManager->get(*screenEvent.getTargetTextureReadySemaphore());
                calleeReadySemaphore = record->semaphore;
                signalValue = record->timelineValue.has_value() ? record->timelineValue.value() : 0;
            }
            auto newDeps = m_createDependenciesPolicy.create(m_deviceInfo, screenEvent.getTexture(),
                                                             screenEvent.getTargetCommandBuffer(), calleeReadySemaphore,
                                                             signalValue);
            auto newHandle = m_calleeDependencyTracker.insert(std::move(newDeps));

            registerNewDependencyPass(m_copyPolicy.getCommandBuffer(), screenEvent.getTargetCommandBuffer());

            screenEvent.getCalleeRegistration() = newHandle;
        }

        auto &calleeDependencies = m_calleeDependencyTracker.get(screenEvent.getCalleeRegistration());
        const vk::Extent2D targetExtent = vk::Extent2D()
                                              .setHeight(calleeDependencies.targetTexture.getBaseExtent().height)
                                              .setWidth(calleeDependencies.targetTexture.getBaseExtent().width);
        auto copyPlan = detail::screen_capture::CopyPlan{.resources = m_resourceContainer.giveMeResource(targetExtent),
                                                         .calleeDependencies = &calleeDependencies};

        // need way to wait for commands to be submitted BEFORE telling worker to start?
        detail::screen_capture::GPUSynchronizationInfo syncInfo = m_copyPolicy.triggerSubmission(copyPlan);

        uint64_t signalValue;
        star::common::casts::SafeCast(syncInfo.signalValue, signalValue);
        createCallbackForSyncingMainRenderer(syncInfo.copyCommandBuffer, screenEvent.getTargetCommandBuffer(),
                                             syncInfo.timelineSemaphoreForMainCopyCommandsDone,
                                             m_deviceInfo.flightTracker->getCurrent().getGlobalFrameCounter(),
                                             syncInfo.signalValue);

        using WritePayload = job::tasks::write_image_to_disk::PoolOwnedWriteImagePayload;
        WritePayload payload{
            .data = std::make_unique<WritePayload::Data>(WritePayload::Data{
                .path = screenEvent.getPath(),
                .imageExtent = copyPlan.calleeDependencies->targetTexture.getBaseExtent(),
                .imageFormat = copyPlan.calleeDependencies->targetTexture.getBaseFormat(),
                .device = m_deviceInfo.device->getVulkanDevice(),
                .waitInfo = std::make_optional(star::core::graphics::SemaphoreSyncPoint{
                    .signalValue = signalValue, .semaphore = syncInfo.timelineSemaphoreForMainCopyCommandsDone}),
                .registrationHandle = copyPlan.resources.bufferInfo.containerRegistration,
                .owningObjectPool = &copyPlan.resources.bufferInfo.container->getBufferPool()})};

        m_workerPolicy.addWriteTask(job::tasks::write_image_to_disk::Create(std::move(payload)));
        keepAlive = true;
    }

    Handle *notificationFromEventBusGetHandle()
    {
        return &m_subscriberHandle;
    }

    void notificationFromEventBusDeleteHandle(const Handle &handle)
    {
        if (m_subscriberHandle == handle)
        {
            m_subscriberHandle = Handle();
        }
    };

    void cleanupDependencies(core::device::StarDevice &device)
    {
        (void)device;
        m_resourceContainer.cleanupRender();
    }

    void registerWithEventBus()
    {
        assert(m_deviceInfo.eventBus != nullptr);

        this->m_deviceInfo.eventBus->subscribe(
            star::event::TriggerScreenshot::GetUniqueTypeName(),
            {[this](const star::common::IEvent &e, bool &keepAlive) { this->eventCallback(e, keepAlive); },
             [this]() -> Handle * { return this->notificationFromEventBusGetHandle(); },
             [this](const Handle &handle) { this->notificationFromEventBusDeleteHandle(handle); }});
    }

    void initCommandBuffer()
    {
        assert(m_deviceInfo.commandManager != nullptr);
        assert(m_deviceInfo.device != nullptr);

        m_copyPolicy.registerWithCommandBufferManager();
    }

    void createCallbackForSyncingMainRenderer(Handle copyCommandBuffer, Handle targetCommandBuffer,
                                              vk::Semaphore signalSemaphore, uint64_t currentFrameCount,
                                              const uint64_t &signalValue)
    {
        assert(m_deviceInfo.eventBus && m_deviceInfo.commandManager);

        core::waiter::sync_renderer::Factory(*m_deviceInfo.eventBus, *m_deviceInfo.commandManager)
            .setWaitPipelineStage(vk::PipelineStageFlagBits::eAllCommands)
            .setCreatedOnFrameCount(std::move(currentFrameCount))
            .setSemaphoreSignalValue(signalValue)
            .setSemaphore(std::move(signalSemaphore))
            .setTargetFrameInFlightIndex(m_deviceInfo.flightTracker->getCurrent().getFrameInFlightIndex())
            .setSourceCommandBuffer(std::move(copyCommandBuffer))
            .setTargetCommandBuffer(std::move(targetCommandBuffer))
            .build();
    }
};
} // namespace star::service