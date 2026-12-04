#include "starlight/service/TransferService.hpp"

#include "core/device/managers/Image.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "starlight/core/Exceptions.hpp"
#include "starlight/core/device/StarDevice.hpp"
#include "starlight/event/GetQueue.hpp"

#include <star_common/HandleTypeRegistry.hpp>

#include <absl/container/flat_hash_map.h>

#include <future>
#include <memory>
#include <utility>

namespace star::service
{
TransferService::TransferService(absl::flat_hash_map<star::Queue_Type, Handle> engineReservedQueues,
                                 size_t targetNumQueuesToUse)
    : m_engineReservedQueues(std::move(engineReservedQueues)), m_selectedQueues(),
      m_targetNumQueuesToUse(targetNumQueuesToUse), m_config(), m_listenerTransferTask(*this),
      m_listenerTextureTransfer(*this), m_listenerBufferTransfer(*this)
{
}

TransferService::TransferService(absl::flat_hash_map<star::Queue_Type, Handle> engineReservedQueues,
                                 TransferServiceConfig config, size_t targetNumQueuesToUse)
    : m_engineReservedQueues(std::move(engineReservedQueues)), m_selectedQueues(),
      m_targetNumQueuesToUse(config.standardPriorityWorkerCount + 1), m_config(std::move(config)),
      m_listenerTransferTask(*this), m_listenerTextureTransfer(*this), m_listenerBufferTransfer(*this)
{
    (void)targetNumQueuesToUse;
}

TransferService::TransferService(TransferService &&other) noexcept
    : m_workerSemaphores(std::move(other.m_workerSemaphores)),
      m_workerQueueFamilyIndices(std::move(other.m_workerQueueFamilyIndices)),
      m_numStandardTransferWorkers(std::move(other.m_numStandardTransferWorkers)),
      m_nextStandardWorker(std::move(other.m_nextStandardWorker)),
      m_engineReservedQueues(std::move(other.m_engineReservedQueues)),
      m_selectedQueues(std::move(other.m_selectedQueues)), m_targetNumQueuesToUse(other.m_targetNumQueuesToUse),
      m_config(other.m_config), m_listenerTransferTask(*this), m_listenerTextureTransfer(*this),
      m_listenerBufferTransfer(*this), m_device(other.m_device), m_graphicsManagers(other.m_graphicsManagers),
      m_eventBus(other.m_eventBus), m_cmdBus(std::move(other.m_cmdBus)), m_taskManager(other.m_taskManager),
      m_workerPool(other.m_workerPool)
{
    if (m_cmdBus != nullptr)
    {
        other.cleanupListeners(*m_cmdBus);
        initListeners(*m_cmdBus);
    }
}

TransferService &TransferService::operator=(TransferService &&other) noexcept
{
    if (this != &other)
    {
        m_workerSemaphores = std::move(other.m_workerSemaphores);

        m_workerQueueFamilyIndices = std::move(other.m_workerQueueFamilyIndices);
        m_numStandardTransferWorkers = std::move(other.m_numStandardTransferWorkers);
        m_nextStandardWorker = std::move(other.m_nextStandardWorker);

        m_device = other.m_device;
        m_graphicsManagers = other.m_graphicsManagers;
        m_eventBus = other.m_eventBus;
        m_cmdBus = std::move(other.m_cmdBus);
        m_taskManager = other.m_taskManager;
        m_workerPool = other.m_workerPool;
        m_engineReservedQueues = std::move(other.m_engineReservedQueues);
        m_selectedQueues = std::move(other.m_selectedQueues);
        m_targetNumQueuesToUse = other.m_targetNumQueuesToUse;
        m_config = other.m_config;

        if (m_cmdBus != nullptr)
        {
            other.cleanupListeners(*m_cmdBus);
            initListeners(*m_cmdBus);
        }
    }

    return *this;
}

void TransferService::setInitParameters(star::service::InitParameters &params)
{
    m_device = &params.device;
    m_graphicsManagers = &params.graphicsManagers;
    m_eventBus = &params.eventBus;
    m_taskManager = &params.taskManager;
    m_cmdBus = &params.commandBus;
}

void TransferService::negotiateWorkers(core::WorkerPool &pool, job::TaskManager &tm)
{
    m_workerPool = &pool;
    m_taskManager = &tm;
}

void TransferService::init()
{
    assert(m_device != nullptr && "Device not saved from initParameters");
    assert(m_graphicsManagers != nullptr && "Graphics managers not saved from initParameters");
    assert(m_eventBus != nullptr && "Event bus not saved from initParameters");
    assert(m_taskManager != nullptr && "Task manager not saved from initParameters");
    assert(m_cmdBus != nullptr);

    selectQueueFamiliesToUse();
    dispatchCreateWorkersFromConfig();
    initSemaphores();
    initListeners(*m_cmdBus);
}

star::command::transfer::SubmitTransferResult TransferService::submitTransferTask(
    job::tasks::transfer::TransferTask task, job::tasks::transfer::TransferPriority priority)
{
    using namespace job::tasks::transfer;
    assert(m_taskManager && "TransferService not initialized");

    auto *payload = static_cast<TransferPayload *>(task.getPayload());
    const bool high = (priority == TransferPriority::High);

    auto applySync = [&](uint16_t id) -> std::pair<core::graphics::SemaphoreSyncPoint, Handle> {
        const size_t index = (id == 0) ? (high ? 1 : 0) : static_cast<size_t>(id + 1);
        auto *record = m_graphicsManagers->semaphoreManager->get(m_workerSemaphores[index]);
        assert(record != nullptr && "Transfer worker semaphore is not registered with the semaphore manager");
        assert(record->isTimelineSemaphore() && "Transfer worker semaphore must be a timeline semaphore");

        // The manager record carries the last value allocated to this worker's timeline; the next submission signals
        // the following value.
        const uint64_t signalValue = ++record->timelineValue.value();
        core::graphics::SemaphoreSyncPoint signal{.signalValue = signalValue, .semaphore = record->semaphore};
        payload->request->workSignalWhenDone = signal;
        return {signal, m_workerSemaphores[index]};
    };

    // High priority -> dedicated worker 0.
    if (high)
    {
        const auto [signal, semaphoreRecord] = applySync(0);

        m_taskManager->submitTask(std::move(task), transferWorkerHandle(0));
        return star::command::transfer::SubmitTransferResult{.semaphore = signal,
                                                             .semaphoreRecord = semaphoreRecord,
                                                             .queueFamilyIndex = m_workerQueueFamilyIndices[0],
                                                             .workerId = uint16_t{0}};
    }

    // Standard: round-robin across 1..N (or worker 0 if only one worker exists).
    const uint16_t initialWorkerId =
        m_numStandardTransferWorkers == 1
            ? uint16_t{0}
            : static_cast<uint16_t>((m_nextStandardWorker++ % m_numStandardTransferWorkers) + 1);

    auto tryWorker = [&](uint16_t id) -> std::optional<star::command::transfer::SubmitTransferResult> {
        const Handle h = transferWorkerHandle(id);
        if (m_taskManager->getIsWorkerQueueFull(task, h))
            return std::nullopt;

        const auto [signal, semaphoreRecord] = applySync(id);
        m_taskManager->submitTask(std::move(task), h);
        return star::command::transfer::SubmitTransferResult{.semaphore = signal,
                                                             .semaphoreRecord = semaphoreRecord,
                                                             .queueFamilyIndex = m_workerQueueFamilyIndices[id],
                                                             .workerId = id};
    };
    if (auto result = tryWorker(initialWorkerId))
        return *result;

    if (m_numStandardTransferWorkers > 1)
    {
        for (size_t i = 1; i <= m_numStandardTransferWorkers; ++i)
        {
            const uint16_t candidate = static_cast<uint16_t>(i);
            if (candidate == initialWorkerId)
                continue;
            if (auto result = tryWorker(candidate))
                return *result;
        }
    }

    // All standard workers full -> fall back to worker 0 (blocks there; its loop drains HP first).
    const auto [signal, semaphoreRecord] = applySync(0);
    m_taskManager->submitTask(std::move(task), transferWorkerHandle(uint16_t{0}));
    return star::command::transfer::SubmitTransferResult{.semaphore = signal,
                                                         .semaphoreRecord = semaphoreRecord,
                                                         .queueFamilyIndex = m_workerQueueFamilyIndices[0],
                                                         .workerId = uint16_t{0}};
}

void TransferService::onSubmitTransfer(star::command::transfer::SubmitTransferTask &cmd)
{
    auto *payload = static_cast<job::tasks::transfer::TransferPayload *>(cmd.task.getPayload());
    const auto priority = payload->priority;

    cmd.getReply().set(submitTransferTask(std::move(cmd.task), priority));
}

void TransferService::onSubmitTexture(star::command::transfer::SubmitTextureTransfer &cmd)
{
    using namespace job::tasks::transfer;

    assert(m_graphicsManagers && m_taskManager && "TransferService not initialized");
    assert(cmd.request != nullptr && "SubmitTextureTransfer requires a transfer request");

    std::promise<core::device::manager::PendingResult<star::StarTextures::Texture>> texturePromise{};
    const Handle image =
        m_graphicsManagers->imageManager.submit(core::device::manager::ImageRequest{texturePromise.get_future()});

    auto interThreadRequest =
        std::make_unique<job::TransferManagerThread::InterThreadRequest>(job::TransferManagerThread::InterThreadRequest{
            .data = job::TransferManagerThread::TextureTransferData{.request = std::move(cmd.request),
                                                                    .slot = std::move(texturePromise)},
        });
    const auto result = submitTransferTask(
        CreateTransferTask(TransferPayload{TransferPriority::Standard, std::move(interThreadRequest)}),
        TransferPriority::Standard);

    cmd.getReply().set({.image = image, .semaphore = result.semaphore, .semaphoreRecord = result.semaphoreRecord});
}

void TransferService::onSubmitBuffer(star::command::transfer::SubmitBufferTransfer &cmd)
{
    using namespace job::tasks::transfer;

    assert(m_graphicsManagers && m_taskManager && "TransferService not initialized");

    // The Buffer manager owns the buffer from here on: its record holds a future the transfer worker fills with the
    // created buffer (or the exception that explains why it failed). No ManagerRenderResource record is allocated for
    // it.
    std::promise<core::device::manager::PendingResult<star::StarBuffers::Buffer>> bufferPromise{};
    const Handle buffer =
        m_graphicsManagers->bufferManager.submit(core::device::manager::BufferRequest{bufferPromise.get_future()});

    auto interThreadRequest =
        std::make_unique<job::TransferManagerThread::InterThreadRequest>(job::TransferManagerThread::InterThreadRequest{
            .data = job::TransferManagerThread::BufferTransferData{.request = std::move(cmd.request),
                                                                   .destination = std::move(bufferPromise)},
        });
    const auto result = submitTransferTask(
        CreateTransferTask(TransferPayload{cmd.priority, std::move(interThreadRequest)}), cmd.priority);

    cmd.getReply().set({.buffer = buffer, .semaphore = result.semaphore, .semaphoreRecord = result.semaphoreRecord});
}

void TransferService::dispatchCreateWorkersFromConfig()
{
    const auto hi = m_config.highPrioritySize;
    const auto std = m_config.standardPrioritySize;

    switch (hi)
    {
    case star::TransferQueueCapacity::Low:
        switch (std)
        {
        case star::TransferQueueCapacity::Low:
            return dispatchCreateWorkers<64, 64>();
        case star::TransferQueueCapacity::Medium:
            return dispatchCreateWorkers<64, 128>();
        case star::TransferQueueCapacity::High:
            return dispatchCreateWorkers<64, 256>();
        case star::TransferQueueCapacity::Ultra:
            return dispatchCreateWorkers<64, 512>();
        }
        break;
    case star::TransferQueueCapacity::Medium:
        switch (std)
        {
        case star::TransferQueueCapacity::Low:
            return dispatchCreateWorkers<128, 64>();
        case star::TransferQueueCapacity::Medium:
            return dispatchCreateWorkers<128, 128>();
        case star::TransferQueueCapacity::High:
            return dispatchCreateWorkers<128, 256>();
        case star::TransferQueueCapacity::Ultra:
            return dispatchCreateWorkers<128, 512>();
        }
        break;
    case star::TransferQueueCapacity::High:
        switch (std)
        {
        case star::TransferQueueCapacity::Low:
            return dispatchCreateWorkers<256, 64>();
        case star::TransferQueueCapacity::Medium:
            return dispatchCreateWorkers<256, 128>();
        case star::TransferQueueCapacity::High:
            return dispatchCreateWorkers<256, 256>();
        case star::TransferQueueCapacity::Ultra:
            return dispatchCreateWorkers<256, 512>();
        }
        break;
    case star::TransferQueueCapacity::Ultra:
        switch (std)
        {
        case star::TransferQueueCapacity::Low:
            return dispatchCreateWorkers<512, 64>();
        case star::TransferQueueCapacity::Medium:
            return dispatchCreateWorkers<512, 128>();
        case star::TransferQueueCapacity::High:
            return dispatchCreateWorkers<512, 256>();
        case star::TransferQueueCapacity::Ultra:
            return dispatchCreateWorkers<512, 512>();
        }
        break;
    }
}

void TransferService::cleanupListeners(star::core::CommandBus &cmdBus)
{
    m_listenerTransferTask.cleanup(cmdBus);
    m_listenerTextureTransfer.cleanup(cmdBus);
    m_listenerBufferTransfer.cleanup(cmdBus);
}

void TransferService::initListeners(star::core::CommandBus &cmdBus)
{
    m_listenerTransferTask.init(cmdBus);
    m_listenerTextureTransfer.init(cmdBus);
    m_listenerBufferTransfer.init(cmdBus);
}

Handle TransferService::transferWorkerHandle(uint16_t workerIndex) const noexcept
{
    return Handle{
        .type = common::HandleTypeRegistry::instance().getTypeGuaranteedExist(job::tasks::transfer::TransferTaskName),
        .id = workerIndex};
}

void TransferService::initSemaphores()
{
    // One semaphore per worker plus one: worker 0 uses [0] for standard and [1] for
    // high-priority submissions; worker N uses [N + 1] (see the applySync helper in submitTransferTask).
    const size_t numWorkers = m_taskManager->getNumOfWorkersForType(transferWorkerHandle(0));
    m_workerSemaphores.resize(numWorkers + 1);

    for (auto &handle : m_workerSemaphores)
    {
        handle =
            m_graphicsManagers->semaphoreManager->submit(star::core::device::manager::SemaphoreRequest(uint64_t{0}));

        const auto *record = m_graphicsManagers->semaphoreManager->get(handle);
        assert(record != nullptr && record->isTimelineSemaphore() &&
               "TransferService requires timeline semaphores from the semaphore manager");
    }
}

void TransferService::shutdown()
{
    if (m_cmdBus != nullptr)
        cleanupListeners(*m_cmdBus);
}

void TransferService::selectQueueFamiliesToUse()
{
    std::unordered_set<uint8_t> engineQueues;
    // get the queue families to avoid we want a dedicated one for the transfer operations
    for (uint8_t i{0}; i < star::Queue_Type::Tpresent; ++i)
    {
        star::Handle eQ;
        const star::Queue_Type type = static_cast<star::Queue_Type>(i);

        m_eventBus->emit(
            star::event::GetQueue::Builder().setQueueData(eQ).setQueueType(type).getEngineDedicatedQueue().build());

        if (eQ.isInitialized())
        {
            auto result = m_graphicsManagers->queueManager.get(eQ);
            engineQueues.insert(result->queue.getParentQueueFamilyIndex());
        }
    }

    m_selectedQueues.reserve(m_targetNumQueuesToUse);

    while (m_selectedQueues.size() < m_targetNumQueuesToUse)
    {
        star::Handle queue;
        // select a queue family to use
        m_eventBus->emit(star::event::GetQueue::Builder()
                             .setQueueData(queue)
                             .setQueueType(star::Queue_Type::Ttransfer)
                             .setAvoidFamilyIndex(engineQueues)
                             .build());

        if (!queue.isInitialized())
        {
            if (m_selectedQueues.size() <= 1)
            {
                star::core::logging::warning(
                    "Rendering device does not have dedicated transfer queue available. Transfer "
                    "service will revert to use default engine queue");
                STAR_THROW("Fallback to using default engine queue not implemented");
            }
            else
            {
                break;
            }
        }

        // drain the family
        const auto selectedIndex =
            static_cast<uint8_t>(m_graphicsManagers->queueManager.get(queue)->queue.getParentQueueFamilyIndex());
        while (queue.isInitialized() && m_selectedQueues.size() < m_targetNumQueuesToUse)
        {
            m_selectedQueues.push_back(queue);
            m_eventBus->emit(star::event::GetQueue::Builder()
                                 .setQueueData(queue)
                                 .setQueueType(star::Queue_Type::Ttransfer)
                                 .setSelectFromFamilyIndex(std::unordered_set<uint8_t>{selectedIndex})
                                 .build());
        }
    }
}
} // namespace star::service