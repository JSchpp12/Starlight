#pragma once

#include "device/StarDevice.hpp"
#include "device/managers/ManagerCommandBuffer.hpp"
#include "starlight/core/CommandBus.hpp"
#include "starlight/core/CommandSubmitter.hpp"
#include "starlight/service/Service.hpp"

#include <star_common/FrameTracker.hpp>
#include <star_common/IDeviceContext.hpp>

#include <absl/container/flat_hash_map.h>

#include <vulkan/vulkan.hpp>

#include <memory>
#include <unordered_set>
#include <vector>

namespace star
{
class ManagerRenderResource;
}

namespace star::job
{
class TaskManager;
namespace complete_tasks
{
class CompleteTask;
}
} // namespace star::job

namespace star::service
{
class Service;
}

namespace star::core
{
class WorkerPool;
}

namespace star::core::device::manager
{
struct GraphicsContainer;
class Image;
class Buffer;
class DescriptorPool;
class Shader;
class Pipeline;
class Semaphore;
class Fence;
} // namespace star::core::device::manager

namespace star::core::device
{
class DeviceContext : public star::common::IDeviceContext
{
  public:
    struct ManagerCommandBufferWrapper
    {
        Handle submit(device::manager::ManagerCommandBuffer::Request request, const uint64_t &frameIndex)
        {
            return m_manager.submit(m_device, frameIndex, request);
        }

        vk::Semaphore update(const common::FrameTracker &frameTracker)
        {
            return m_manager.update(m_device, frameTracker, m_eventBus);
        }

        StarDevice &m_device;
        manager::ManagerCommandBuffer &m_manager;
        common::EventBus &m_eventBus;
    };
    DeviceContext();
    explicit DeviceContext(StarDevice device);

    virtual ~DeviceContext();
    DeviceContext(DeviceContext &&other);
    DeviceContext &operator=(DeviceContext &&other);
    DeviceContext(const DeviceContext &) = delete;
    DeviceContext &operator=(const DeviceContext &) = delete;

    void init(const Handle &deviceID, common::FrameTracker::Setup setup, vk::Extent2D engineResolution);

    void waitIdle();

    void prepareForNextFrame();

    CommandSubmitter begin()
    {
        return CommandSubmitter([this](star::common::IServiceCommand &cmd) { this->submit(cmd); }, m_commandBus);
    }

    void cleanupRender();

    void registerService(service::Service service);

    void manualTriggerOfCheckForMessages();

    void submit(star::common::IServiceCommand &command);

    StarDevice &getDevice()
    {
        return m_device;
    }
    const StarDevice &getDevice() const
    {
        return m_device;
    }

    manager::Image &getImageManager();
    const manager::Image &getImageManager() const;

    manager::Buffer &getBufferManager();
    const manager::Buffer &getBufferManager() const;

    common::EventBus &getEventBus()
    {
        return m_eventBus;
    }
    const common::EventBus &getEventBus() const
    {
        return m_eventBus;
    }

    job::TaskManager &getManager();
    const job::TaskManager &getManager() const;

    ManagerCommandBufferWrapper getManagerCommandBuffer()
    {
        assert(m_commandBufferManager);

        return ManagerCommandBufferWrapper{
            .m_device = m_device, .m_manager = *m_commandBufferManager, .m_eventBus = m_eventBus};
    }

    ManagerRenderResource &getManagerRenderResource()
    {
        assert(m_renderResourceManager && "Manager not properly created");

        return *m_renderResourceManager;
    }
    const ManagerRenderResource &getManagerRenderResource() const
    {
        assert(m_renderResourceManager && "Manager not properly created");

        return *m_renderResourceManager;
    }

    manager::GraphicsContainer &getGraphicsManagers();
    const manager::GraphicsContainer &getGraphicsManagers() const;

    manager::DescriptorPool &getDescriptorPoolManager();
    const manager::DescriptorPool &getDescriptorPoolManager() const;

    manager::Shader &getShaderManager();
    const manager::Shader &getShaderManager() const;

    manager::Pipeline &getPipelineManager();
    const manager::Pipeline &getPipelineManager() const;

    manager::Semaphore &getSemaphoreManager();
    const manager::Semaphore &getSemaphoreManager() const;

    manager::Fence &getFenceManager();
    const manager::Fence &getFenceManager() const;

    const Handle &getDeviceID() const
    {
        return m_deviceID;
    }

    job::TaskManager &getTaskManager();
    const job::TaskManager &getTaskManager() const;

    const common::FrameTracker &frameTracker() const;

    const vk::Extent2D &getEngineResolution() const
    {
        return m_engineResolution;
    }

    core::CommandBus &getCmdBus()
    {
        return m_commandBus;
    }
    const core::CommandBus &getCmdBus() const
    {
        return m_commandBus;
    }
    // void broadcastFramePrepToService();

  private:
    StarDevice m_device;
    bool m_ownsResources = false;
    Handle m_deviceID;
    common::EventBus m_eventBus;
    core::CommandBus m_commandBus;
    std::unique_ptr<job::TaskManager> m_taskManager;
    std::unique_ptr<manager::GraphicsContainer> m_graphicsManagers;
    std::unique_ptr<manager::ManagerCommandBuffer> m_commandBufferManager;
    std::unique_ptr<ManagerRenderResource> m_renderResourceManager;
    std::vector<service::Service> m_services;
    vk::Extent2D m_engineResolution;
    QueueFamilyIndices m_familyIndices;

    std::unordered_set<uint32_t> gatherEngineDedicatedQueueFamilyIndices();

    void handleCompleteMessages(const uint8_t maxMessageCounter = 0);

    void processCompleteMessage(job::complete_tasks::CompleteTask completeTask);

    void setAllServiceParameters();

    void initWorkers(core::WorkerPool &pool, absl::flat_hash_map<star::Queue_Type, Handle> engineReserved,
                     uint8_t numFramesInFlight);

    void shutdownServices();

    void logInit(uint8_t numFramesInFlight) const;

    void initServices(core::WorkerPool &pool, std::vector<Handle> queueHandles,
                      absl::flat_hash_map<star::Queue_Type, Handle> engineReserved, StarDevice &device,
                      common::FrameTracker::Setup frameSetup);

    std::vector<Handle> processAvailableQueues();

    void broadcastFrameStart();

    Handle getQueueOfType(const std::vector<Handle> &allQueueHandles, const star::Queue_Type &type,
                          const std::unordered_set<uint32_t> *queueFamilyIndsToAvoid);

    absl::flat_hash_map<star::Queue_Type, Handle> selectEngineReservedQueues(
        const std::vector<Handle> &allQueueHandles);

    void finalizeServices(core::WorkerPool &pool, std::vector<Handle> queueHandles,
                          absl::flat_hash_map<star::Queue_Type, Handle> engineReserved,
                          common::FrameTracker::Setup frameSetup, StarDevice &device);

    service::Service createQueueOwnershipService(std::vector<Handle> queueHandles,
                                                 absl::flat_hash_map<star::Queue_Type, Handle> engineReserved);

    service::Service createTransferService(absl::flat_hash_map<star::Queue_Type, Handle> engineReserved);

    service::Service createSceneLoaderService();

    std::unique_ptr<manager::ManagerCommandBuffer> createManagerCommandBuffer(
        const absl::flat_hash_map<star::Queue_Type, Handle> &engineReserved);
};
} // namespace star::core::device