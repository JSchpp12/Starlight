#pragma once

#include "starlight/wrappers/graphics/StarQueueFamily.hpp"

#include <set>
#include <vulkan/vulkan.hpp>
#include <unordered_map>

namespace star
{

class QueueFamilyIndices
{
  public:
    void registerFamily(const uint32_t &familyIndex, const vk::QueueFlags &queueSupport,
                        const vk::Bool32 &presentSupport, const uint32_t &familyQueueCount);

    // check if queue families are all separate -- this means more parallel work
    bool isOptimalSupport(const bool needsPresentationSupport) const;

    bool isFullySupported(const bool needsPresentationSupport) const;

    bool isSuitable(const bool needsPresentationSupport) const;

    uint32_t getNumQueuesForIndex(const uint32_t &index)
    {
        return this->m_familyIndexQueueCount[index];
    }

    vk::QueueFlags getSupportForIndex(const uint32_t &index)
    {
        return this->m_familyIndexQueueSupport[index];
    }

    const std::set<uint32_t> &getUniques() const
    {
        return this->m_allIndicies;
    }

    bool getSupportsPresentForIndex(const uint32_t &index)
    {
        return this->m_presentFamilies.find(index) != this->m_presentFamilies.end();
    }

    std::vector<StarQueueFamily> getQueueFamilies(); 

  private:
    std::set<uint32_t> m_allIndicies = std::set<uint32_t>();
    std::unordered_map<uint32_t, vk::QueueFlags> m_familyIndexQueueSupport =
        std::unordered_map<uint32_t, vk::QueueFlags>();
    std::unordered_map<uint32_t, uint32_t> m_familyIndexQueueCount = std::unordered_map<uint32_t, uint32_t>();
    std::set<uint32_t> m_graphicsFamilies = std::set<uint32_t>();
    std::set<uint32_t> m_presentFamilies = std::set<uint32_t>();
    std::set<uint32_t> m_transferFamilies = std::set<uint32_t>();
    std::set<uint32_t> m_computeFamilies = std::set<uint32_t>();
};
} // namespace star