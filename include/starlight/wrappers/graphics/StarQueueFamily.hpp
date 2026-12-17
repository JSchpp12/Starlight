#pragma once

#include "Enums.hpp"
#include "StarCommandPool.hpp"
#include "StarQueue.hpp"

#include <vulkan/vulkan.hpp>

#include <memory>
#include <vector>

namespace star
{
class StarQueueFamily
{
  public:
    StarQueueFamily(const uint32_t &queueFamilyIndex, const uint32_t &queueCount, const vk::QueueFlags &support,
                    const bool &presentationSupport);

    void init(vk::Device &vulkanDeviceToUse);

    std::vector<StarQueue> &getQueues()
    {
        return this->m_queues;
    }

    std::shared_ptr<StarCommandPool> createCommandPool(const bool &setAutoReset);

    bool doesSupport(const vk::QueueFlags &querySupport, const bool &queryPresentationSupport) const;

    bool doesSupport(const vk::QueueFlags &querySupport) const;

    uint32_t getQueueCount() const
    {
        return this->m_queueCount;
    }

    uint32_t getQueueFamilyIndex() const
    {
        return this->m_queueFamilyIndex;
    }
    vk::QueueFlags &getSupport()
    {
        return m_support;
    }
    const std::vector<float> &getQueuePriorities() const
    {
        return m_queuePriority;
    }

  private:
    uint32_t m_queueFamilyIndex;
    uint32_t m_queueCount;
    vk::QueueFlags m_support;
    bool m_presentationSupport;
    std::vector<float> m_queuePriority = std::vector<float>();
    vk::Device *m_vulkanDevice = nullptr;

    std::vector<StarQueue> m_queues;

    std::vector<StarQueue> createQueues(vk::Device *device, const uint32_t &familyIndex, const size_t &numToCreate);
};
} // namespace star