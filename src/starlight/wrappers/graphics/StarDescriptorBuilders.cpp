#include "StarDescriptorBuilders.hpp"

#include "core/logging/LoggingFactory.hpp"
#include "starlight/core/Exceptions.hpp"

namespace star
{
StarDescriptorSetLayout::Builder &StarDescriptorSetLayout::Builder::addBinding(uint32_t binding,
                                                                               vk::DescriptorType descriptorType,
                                                                               vk::ShaderStageFlags stageFlags,
                                                                               uint32_t count)
{
    assert(m_bindings.count(binding) == 0 && "Binding already in use");
    vk::DescriptorSetLayoutBinding layoutBinding{};
    layoutBinding.binding = binding;
    layoutBinding.descriptorType = descriptorType;
    layoutBinding.descriptorCount = count;
    layoutBinding.stageFlags = stageFlags;

    this->m_bindings[binding] = layoutBinding;
    return *this;
}

bool StarDescriptorSetLayout::isCompatibleWith(const StarDescriptorSetLayout &compare) const
{
    if (compare.m_bindings.size() != this->m_bindings.size())
        return false;

    for (const auto &binding : this->m_bindings)
    {
        // check if the other layout has a binding of the same type
        if (compare.m_bindings.find(binding.first) == compare.m_bindings.end() ||
            binding.second.descriptorType != compare.m_bindings.at(binding.first).descriptorType)
        {
            return false;
        }
    }
    return true;
}

void StarDescriptorSetLayout::prepRender(core::device::StarDevice &device)
{
    if (this->m_descriptorSetLayout != VK_NULL_HANDLE)
        return;

    m_descriptorSetLayout = buildSetLayout(device);
}

void StarDescriptorSetLayout::cleanupRender(core::device::StarDevice &device)
{
    device.getVulkanDevice().destroyDescriptorSetLayout(this->m_descriptorSetLayout);
    this->m_descriptorSetLayout = VK_NULL_HANDLE;
}

vk::DescriptorSetLayout StarDescriptorSetLayout::buildSetLayout(star::core::device::StarDevice &device) const
{
    std::vector<vk::DescriptorSetLayoutBinding> setLayoutBindings;
    setLayoutBindings.reserve(m_bindings.size());
    for (auto &binding : m_bindings)
    {
        setLayoutBindings.push_back(binding.second);
    }

    vk::DescriptorSetLayoutCreateInfo createInfo{};
    createInfo.sType = vk::StructureType::eDescriptorSetLayoutCreateInfo;
    createInfo.bindingCount = static_cast<uint32_t>(setLayoutBindings.size());
    createInfo.pBindings = setLayoutBindings.data();

    auto layout = device.getVulkanDevice().createDescriptorSetLayout(createInfo);
    if (!layout)
    {
        throw std::runtime_error("failed to create descriptor set layout");
    }
    return layout;
}

/* Descriptor Pool */
StarDescriptorPool::Builder &StarDescriptorPool::Builder::addPoolSize(vk::DescriptorType descriptorType, uint32_t count)
{
    // check if pool already contains descriptorType
    for (int i = 0; i < this->m_poolSizes.size(); i++)
    {
        if (this->m_poolSizes.at(i).type == descriptorType)
        {
            this->m_poolSizes.at(i).descriptorCount = this->m_poolSizes.at(i).descriptorCount + count;
            return *this;
        }
    }

    // new type add to pool
    this->m_poolSizes.push_back({descriptorType, count});
    return *this;
}

StarDescriptorPool::Builder &StarDescriptorPool::Builder::setPoolFlags(vk::DescriptorPoolCreateFlags flags)
{
    this->m_poolFlags = flags;
    return *this;
}

StarDescriptorPool::Builder &StarDescriptorPool::Builder::setMaxSets(uint32_t count)
{
    this->m_maxSets = count;
    return *this;
}

std::unique_ptr<StarDescriptorPool> StarDescriptorPool::Builder::build() const
{
    return std::make_unique<StarDescriptorPool>(m_device, this->m_maxSets, this->m_poolFlags, this->m_poolSizes);
}

StarDescriptorPool::StarDescriptorPool(core::device::StarDevice &device, uint32_t maxSets,
                                       vk::DescriptorPoolCreateFlags poolFlags,
                                       const std::vector<vk::DescriptorPoolSize> &poolSizes)
    : m_device(device)
{
    vk::DescriptorPoolCreateInfo createInfo{};
    createInfo.sType = vk::StructureType::eDescriptorPoolCreateInfo;
    createInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    createInfo.pPoolSizes = poolSizes.data();
    createInfo.maxSets = maxSets;
    createInfo.flags = poolFlags;

    this->m_descriptorPool = m_device.getVulkanDevice().createDescriptorPool(createInfo);
    if (!this->m_descriptorPool)
    {
        throw std::runtime_error("Unable to create descriptor pool");
    }
}

StarDescriptorPool::~StarDescriptorPool()
{
    m_device.getVulkanDevice().destroyDescriptorPool(this->m_descriptorPool);
}

vk::DescriptorPool StarDescriptorPool::getDescriptorPool()
{
    return this->m_descriptorPool;
}

bool StarDescriptorPool::allocateDescriptorSet(const vk::DescriptorSetLayout descriptorSetLayout,
                                               vk::DescriptorSet &descriptorSet)
{
    vk::DescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = vk::StructureType::eDescriptorSetAllocateInfo;
    allocInfo.descriptorPool = this->m_descriptorPool;
    allocInfo.pSetLayouts = &descriptorSetLayout;
    allocInfo.descriptorSetCount = 1;

    auto result = m_device.getVulkanDevice().allocateDescriptorSets(&allocInfo, &descriptorSet);

    if (result != vk::Result::eSuccess)
    {
        std::string msg = "Failed to allocate descriptor set with error: ";
        if (result == vk::Result::eErrorOutOfPoolMemory)
            msg += "Out of pool memory";
        else
            msg += "Unknown error";

        star::core::logging::error(msg);

        return false;
    }

    return true;
}

void StarDescriptorPool::freeDescriptors(std::vector<vk::DescriptorSet> &descriptors) const
{
    m_device.getVulkanDevice().freeDescriptorSets(this->m_descriptorPool, descriptors);
}

void StarDescriptorPool::resetPool()
{
    m_device.getVulkanDevice().resetDescriptorPool(this->m_descriptorPool);
}

/* Descriptor Writer */

StarDescriptorWriter::StarDescriptorWriter(core::device::StarDevice &device, StarDescriptorSetLayout &setLayout,
                                           StarDescriptorPool &pool)
    : m_device(device), m_setLayout{setLayout}, m_pool{pool}
{
}

StarDescriptorWriter &StarDescriptorWriter::writeBuffer(uint32_t binding, vk::DescriptorBufferInfo &bufferInfos)
{
    assert(this->m_setLayout.m_bindings.count(binding) == 1 && "Layout does not contain binding specified");

    auto &bindingDescription = m_setLayout.m_bindings[binding];
    assert(bindingDescription.descriptorCount == 1 && "Binding single descriptor info, but binding expects multiple");

    for (auto &set : this->m_writeSets)
    {
        if (set.binding == binding)
        {
            set = FullDescriptorInfo(bufferInfos, bindingDescription.descriptorType, binding);
            return *this;
        }
    }

    this->m_writeSets.push_back(FullDescriptorInfo(bufferInfos, bindingDescription.descriptorType, binding));
    return *this;
}

StarDescriptorWriter &StarDescriptorWriter::writeImage(uint32_t binding, vk::DescriptorImageInfo &imageInfo)
{
    assert(this->m_setLayout.m_bindings.count(binding) == 1 && "Layout does not contain specified binding");

    auto &bindingDescription = m_setLayout.m_bindings[binding];
    assert(bindingDescription.descriptorCount == 1 && "Binding single descriptor info, but binding expects multiple");

    // Replace an existing write for this binding: rebuilds (e.g. a material resource swap) reuse one writer for the
    // lifetime of the set, so appending would grow writeSets without bound.
    for (auto &set : this->m_writeSets)
    {
        if (set.binding == binding)
        {
            set = FullDescriptorInfo(imageInfo, bindingDescription.descriptorType, binding);
            return *this;
        }
    }

    this->m_writeSets.push_back(FullDescriptorInfo(imageInfo, bindingDescription.descriptorType, binding));

    return *this;
}

vk::DescriptorSet StarDescriptorWriter::build()
{
    if (m_allocatedSet == VK_NULL_HANDLE)
    {
        bool success = this->m_pool.allocateDescriptorSet(m_setLayout.getDescriptorSetLayout(), m_allocatedSet);
        if (!success)
        {
            STAR_THROW("Failed to allocate descriptor set");
        }
    }

    overwrite(m_allocatedSet);

    return m_allocatedSet;
}

void StarDescriptorWriter::overwrite(vk::DescriptorSet &set)
{
    std::vector<vk::WriteDescriptorSet> nSet;

    for (auto &write : this->m_writeSets)
    {
        auto newSet = write.getSetInfo();
        newSet.dstSet = set;
        nSet.push_back(newSet);
    }

    m_device.getVulkanDevice().updateDescriptorSets(nSet, nullptr);
}
} // namespace star