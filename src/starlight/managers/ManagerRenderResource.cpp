#include "managers/ManagerRenderResource.hpp"

#include "core/logging/LoggingFactory.hpp"
#include "device/StarDevice.hpp"
#include "job/TransferWorker.hpp"
#include "job/tasks/TransferTask.hpp"
#include "starlight/command/transfer/SubmitTransferTask.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

std::unordered_map<star::Handle, star::core::device::StarDevice *, star::HandleHash>
    star::ManagerRenderResource::m_devices;
std::unordered_map<star::Handle,
                   std::unique_ptr<star::core::ManagedHandleContainer<
                       star::ManagerRenderResource::FinalizedResourceRequest<star::StarBuffers::Buffer>>>,
                   star::HandleHash>
    star::ManagerRenderResource::m_bufferStorage;
star::core::CommandBus *star::ManagerRenderResource::m_cmdBus = nullptr;

void star::ManagerRenderResource::init(const Handle &deviceID, star::core::device::StarDevice *device,
                                       star::core::CommandBus &cmdBus)
{
    m_devices.insert(std::make_pair(deviceID, std::move(device)));
    m_bufferStorage.insert(std::make_pair(
        deviceID,
        std::make_unique<core::ManagedHandleContainer<FinalizedResourceRequest<star::StarBuffers::Buffer>>>(
            common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName), 20000,
            50)));

    m_cmdBus = &cmdBus;
}

star::Handle star::ManagerRenderResource::addRequest(const Handle &deviceID)
{
    Handle newBufferHandle = m_bufferStorage.at(deviceID)->insert(FinalizedResourceRequest<star::StarBuffers::Buffer>());

    m_bufferStorage.at(deviceID)->get(newBufferHandle).cpuWorkDoneByTransferThread.store(true);

    return newBufferHandle;
}

star::Handle star::ManagerRenderResource::addRequest(const Handle &deviceID,
                                                     std::unique_ptr<star::TransferRequest::Buffer> newRequest,
                                                     vk::Semaphore *consumingQueueCompleteSemaphore,
                                                     uint32_t *outTransferQueueFamilyIndex)
{
    assert(m_devices.contains(deviceID) && "Device has not been properly initialized");

    Handle newBufferHandle = m_bufferStorage.at(deviceID)->insert(FinalizedResourceRequest<star::StarBuffers::Buffer>());
    auto &newFull = m_bufferStorage.at(deviceID)->get(newBufferHandle);

    newFull.cpuWorkDoneByTransferThread.store(false);

    auto request =
        std::make_unique<job::TransferManagerThread::InterThreadRequest>(job::TransferManagerThread::InterThreadRequest{
            .data = job::TransferManagerThread::BufferTransferData{.request = std::move(newRequest),
                                                                   .destination = &newFull.resource},
            .gpuDoneNotificationToMain = &newFull.cpuWorkDoneByTransferThread,
        });

    command::transfer::SubmitTransferTask cmd{job::tasks::transfer::CreateTransferTask(
        job::tasks::transfer::TransferPayload{job::tasks::transfer::TransferPriority::Standard, std::move(request)})};

    m_cmdBus->submit(cmd);
    const auto result = cmd.getReply().get();

    if (outTransferQueueFamilyIndex != nullptr)
        *outTransferQueueFamilyIndex = result.queueFamilyIndex;

    newFull.gpuWorkDoneSignal = UploadSignal{.signal = result.semaphore, .record = result.semaphoreRecord};
    return newBufferHandle;
}

void star::ManagerRenderResource::updateRequest(const Handle &deviceID,
                                                std::unique_ptr<TransferRequest::Buffer> newRequest,
                                                const star::Handle &handle,
                                                std::optional<core::graphics::SemaphoreSyncPoint> waitInfo,
                                                uint32_t *outTransferQueueFamilyIndex)
{
    assert(!waitInfo.has_value() || (waitInfo.has_value() && waitInfo.value().semaphore != VK_NULL_HANDLE) &&
                                        "Provided semaphore for waitInfo is not valid.");

    auto &container = m_bufferStorage.at(deviceID)->get(handle);

    if (!container.cpuWorkDoneByTransferThread.load())
    {
        container.cpuWorkDoneByTransferThread.wait(false);
    }
    container.cpuWorkDoneByTransferThread.store(false);

    star::core::graphics::WorkWaitInfo workWaitOn;
    const auto addWait = [&workWaitOn](const star::core::graphics::SemaphoreSyncPoint &info) {
        if (info.semaphore == VK_NULL_HANDLE)
            return;

        const auto existing = std::find_if(workWaitOn.waits.begin(), workWaitOn.waits.begin() + workWaitOn.count,
                                           [&info](const auto &wait) { return wait.semaphore == info.semaphore; });
        if (existing == workWaitOn.waits.begin() + workWaitOn.count)
        {
            assert(workWaitOn.count < workWaitOn.waits.size() && "Too many transfer wait dependencies");
            workWaitOn.waits[workWaitOn.count++] = info;
        }
        else if (existing->signalValue < info.signalValue)
        {
            *existing = info;
        }
    };

    // Reused buffers must serialize their writes even when no consumer wait was supplied. Retain a caller-provided
    // wait as well: it protects a graphics or compute submission which may still be reading this buffer.
    // The stored signal carries the exact value this buffer's own upload raises, so the rewrite waits for that upload
    // only rather than for everything allocated on that worker's timeline since.
    if (container.gpuWorkDoneSignal.has_value())
        addWait(container.gpuWorkDoneSignal->signal);
    if (waitInfo.has_value())
        addWait(waitInfo.value());

    auto request =
        std::make_unique<job::TransferManagerThread::InterThreadRequest>(job::TransferManagerThread::InterThreadRequest{
            .data = job::TransferManagerThread::BufferTransferData{.request = std::move(newRequest),
                                                                   .destination = &container.resource},
            .workWaitOn = std::move(workWaitOn),
            .gpuDoneNotificationToMain = &container.cpuWorkDoneByTransferThread,
        });
    command::transfer::SubmitTransferTask cmd{job::tasks::transfer::CreateTransferTask(
        job::tasks::transfer::TransferPayload{job::tasks::transfer::TransferPriority::Standard, std::move(request)})};

    m_cmdBus->submit(cmd);
    const auto result = cmd.getReply().get(); // synchronous: already populated
    container.gpuWorkDoneSignal = UploadSignal{.signal = result.semaphore, .record = result.semaphoreRecord};

    if (outTransferQueueFamilyIndex != nullptr)
        *outTransferQueueFamilyIndex = result.queueFamilyIndex;
}

bool star::ManagerRenderResource::isReady(const Handle &deviceID, const Handle &handle)
{
    if (handle.getType() ==
        common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName))
    {
        return m_bufferStorage.at(deviceID)->get(handle).cpuWorkDoneByTransferThread.load();
    }
    STAR_THROW("Invalid type provided");
}

bool star::ManagerRenderResource::isPending(const Handle &deviceID, const Handle &handle)
{
    if (handle.getType() ==
        common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName))
    {
        return !m_bufferStorage.at(deviceID)->get(handle).cpuWorkDoneByTransferThread.load();
    }
    STAR_THROW("Invalid type provided");
}

void star::ManagerRenderResource::waitForReady(const Handle &deviceID, const Handle &handle)
{
    assert(deviceID.getType() ==
           common::HandleTypeRegistry::instance().getType(common::special_types::DeviceTypeName).value());

    boost::atomic<bool> *fence = nullptr;

    if (handle.getType() ==
        common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName))
    {
        fence = &m_bufferStorage.at(deviceID)->get(handle).cpuWorkDoneByTransferThread;
    }
    else
    {
        STAR_THROW("Invalid handle type");
    }

    assert(fence != nullptr && "Fence not valid or found");
    if (!fence->load())
    {
        fence->wait(false);
    }
}

bool star::ManagerRenderResource::waitForReadyUntil(const Handle &deviceID, const Handle &handle,
                                                     std::chrono::steady_clock::time_point deadline)
{
    assert(deviceID.getType() ==
           common::HandleTypeRegistry::instance().getType(common::special_types::DeviceTypeName).value());

    if (handle.getType() !=
        common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName))
        STAR_THROW("Invalid handle type");

    auto *fence = &m_bufferStorage.at(deviceID)->get(handle).cpuWorkDoneByTransferThread;
    assert(fence != nullptr && "Fence not valid or found");

    // boost::atomic::wait has no timed variant; poll the publication flag until the deadline.
    while (!fence->load())
    {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    return true;
}

star::StarBuffers::Buffer &star::ManagerRenderResource::getBuffer(const Handle &deviceID, const star::Handle &handle)
{
    assert(handle.getType() ==
               common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName) &&
           "Handle provided is not a buffer handle");

    auto &container = m_bufferStorage.at(deviceID)->get(handle);
    if (!container.resource)
    {
        // Wait for the transfer thread to finish reporting on the request.
        if (!container.cpuWorkDoneByTransferThread.load())
            container.cpuWorkDoneByTransferThread.wait(false);

        // The wait may have published the resource; only fail soft when it is genuinely absent.
        if (!container.resource)
        {
            core::logging::warning(
                "ManagerRenderResource: transfer finished without a buffer; returning a blank buffer");
            static StarBuffers::Buffer blankBuffer{};
            return blankBuffer;
        }
    }

    return *container.resource;
}

void star::ManagerRenderResource::cleanup(const Handle &deviceID, core::device::StarDevice &device)
{
    m_bufferStorage.at(deviceID)->cleanupAll(&device);
    m_bufferStorage.at(deviceID).reset();

    m_cmdBus = nullptr;
}
