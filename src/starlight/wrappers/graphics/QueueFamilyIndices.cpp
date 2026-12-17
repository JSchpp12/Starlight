#include "starlight/wrappers/graphics/QueueFamilyIndices.hpp"

void star::QueueFamilyIndices::registerFamily(const uint32_t &familyIndex, const vk::QueueFlags &queueSupport,
                                               const vk::Bool32 &presentSupport, const uint32_t &familyQueueCount)
{
    this->m_familyIndexQueueCount[familyIndex] = familyQueueCount;
    this->m_familyIndexQueueSupport[familyIndex] = queueSupport;
    this->m_allIndicies.insert(familyIndex);

    if (presentSupport)
        this->m_presentFamilies.insert(familyIndex);

    if (queueSupport & vk::QueueFlagBits::eGraphics)
        this->m_graphicsFamilies.insert(familyIndex);

    if (queueSupport & vk::QueueFlagBits::eTransfer)
        this->m_transferFamilies.insert(familyIndex);

    if (queueSupport & vk::QueueFlagBits::eCompute)
        this->m_computeFamilies.insert(familyIndex);
}

bool star::QueueFamilyIndices::isOptimalSupport(const bool needsPresentationSupport) const
{
    if (!this->isFullySupported(needsPresentationSupport))
    {
        return false;
    }

    std::vector<uint32_t> base{};
    // select presentation
    if (needsPresentationSupport)
    {
        // select queue with present + graphics

        std::vector<uint32_t> found;
        std::set_intersection(this->m_graphicsFamilies.begin(), this->m_graphicsFamilies.end(),
                              this->m_presentFamilies.begin(), this->m_presentFamilies.end(), std::back_inserter(found));
        if (found.size() > 0)
            base.push_back(found[0]);
        else
        {
            return false;
        }
    }
    else
    {
        auto it = m_graphicsFamilies.begin();
        if (it != m_graphicsFamilies.end())
        {
            base.push_back(*it);
        }
        else
        {
            return false;
        }
    }

    // select compute
    {
        std::vector<uint32_t> found;
        std::set_difference(this->m_computeFamilies.begin(), this->m_computeFamilies.end(), base.begin(), base.end(),
                            std::back_inserter(found));
        if (found.size() > 0)
            base.push_back(found[0]);
        else
            return false;
    }

    // select transfer
    {
        std::vector<uint32_t> found;
        std::set_difference(this->m_transferFamilies.begin(), this->m_transferFamilies.end(), base.begin(), base.end(),
                            std::back_inserter(found));
        if (found.size() > 0)
            base.push_back(found[0]);
        else
            return false;
    }

    return true;
}

bool star::QueueFamilyIndices::isFullySupported(const bool needsPresentationSupport) const
{
    if (needsPresentationSupport)
    {
        return this->m_graphicsFamilies.size() > 0 && this->m_transferFamilies.size() > 0 &&
               this->m_computeFamilies.size() > 0 && this->m_presentFamilies.size() > 0;
    }

    return this->m_graphicsFamilies.size() > 0 && this->m_transferFamilies.size() > 0 && this->m_computeFamilies.size() > 0;
}

bool star::QueueFamilyIndices::isSuitable(const bool needsPresentationSupport) const
{
    if (needsPresentationSupport)
    {
        return m_graphicsFamilies.size() > 0 && m_presentFamilies.size() > 0;
    }
    return m_graphicsFamilies.size() > 0;
}

std::vector<star::StarQueueFamily> star::QueueFamilyIndices::getQueueFamilies()
{
    std::vector<StarQueueFamily> queueFamilies = std::vector<StarQueueFamily>();
    for (auto uniqueIndex : getUniques())
    {
        queueFamilies.emplace_back(uniqueIndex, getNumQueuesForIndex(uniqueIndex),
                                   getSupportForIndex(uniqueIndex),
                                   getSupportsPresentForIndex(uniqueIndex));
    }

    return queueFamilies;
}