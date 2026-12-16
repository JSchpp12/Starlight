#include "starlight/service/detail/material/SwapRetirements.hpp"

#include "core/logging/LoggingFactory.hpp"
#include "device/StarDevice.hpp"
#include "device/managers/Buffer.hpp"
#include "device/managers/Image.hpp"
#include "starlight/core/helper/resource/ResourceHelpers.hpp"

#include <vulkan/vulkan.hpp>

namespace star::service::detail::material
{
bool SwapRetirements::recordPendingSwap(const star::Handle &material, PendingSwap record)
{
    if (m_pendingSwaps.contains(material))
        return false;

    m_pendingSwaps.emplace(material, std::move(record));
    return true;
}

std::optional<PendingSwap> SwapRetirements::takePendingSwap(const star::Handle &material)
{
    const auto pending = m_pendingSwaps.find(material);
    if (pending == m_pendingSwaps.end())
        return std::nullopt;

    PendingSwap record = std::move(pending->second);
    m_pendingSwaps.erase(pending);
    return record;
}

void SwapRetirements::park(const star::Handle &resource,
                           const std::optional<star::core::graphics::SemaphoreSyncPoint> &gate)
{
    if (!resource.isInitialized())
        return;

    if (!gate.has_value())
        core::logging::warning("SwapRetirements: no recording gate available for a retired resource; "
                               "held until teardown");

    m_retired.push_back(RetiredResource{.handle = resource, .gate = gate});
}

void SwapRetirements::drain(core::device::StarDevice &device, core::device::manager::Image &imageManager,
                            core::device::manager::Buffer &bufferManager)
{
    const vk::Device vulkanDevice = device.getVulkanDevice();

    for (auto it = m_retired.begin(); it != m_retired.end();)
    {
        if (!it->gate || vulkanDevice.getSemaphoreCounterValue(it->gate->semaphore) < it->gate->signalValue)
        {
            ++it;
            continue;
        }

        const auto deleteResult = core::TryDeletePublishedResource(device, imageManager, bufferManager, it->handle);
        if (deleteResult == core::PublishedResourceDeleteResult::Deferred)
        {
            // A slot whose producer has not published yet still belongs to that producer; deleting it would strand
            // the texture it later creates. Retry next frame.
            ++it;
            continue;
        }

        if (deleteResult == core::PublishedResourceDeleteResult::UnknownType)
            core::logging::warning("SwapRetirements: retired resource has an unknown handle type; dropping it");

        it = m_retired.erase(it);
    }
}

void SwapRetirements::shutdown(core::device::StarDevice &device, core::device::manager::Image &imageManager,
                               core::device::manager::Buffer &bufferManager)
{
    // The device is idle at this point, so a published resource can be destroyed now. A slot that is still pending
    // belongs to its producer and the manager, and is left alone. Entries parked without a gate are only freed
    // here.
    for (const auto &retired : m_retired)
    {
        if (core::TryDeletePublishedResource(device, imageManager, bufferManager, retired.handle) ==
            core::PublishedResourceDeleteResult::UnknownType)
        {
            core::logging::warning("SwapRetirements: retired resource has an unknown handle type");
        }
    }

    m_retired.clear();
}
} // namespace star::service::detail::material
