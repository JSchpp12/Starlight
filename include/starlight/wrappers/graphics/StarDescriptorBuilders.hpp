#pragma once

#include "device/StarDevice.hpp"

#include <vulkan/vulkan.hpp>

#include <memory>
#include <unordered_map>

namespace star
{
class StarDescriptorSetLayout
{
  public:
    class Builder
    {
      public:
        Builder()
        {
        }

        Builder &addBinding(uint32_t binding, vk::DescriptorType descriptorType, vk::ShaderStageFlags stageFlags,
                            uint32_t count = 1);
        std::unique_ptr<StarDescriptorSetLayout> build() const
        {
            return std::make_unique<StarDescriptorSetLayout>(this->m_bindings);
        }
        std::unique_ptr<StarDescriptorSetLayout> build(core::device::StarDevice &device) const
        {
            auto newLayout = std::make_unique<StarDescriptorSetLayout>(m_bindings);
            newLayout->prepRender(device);
            return newLayout;
        }

      private:
        std::unordered_map<uint32_t, vk::DescriptorSetLayoutBinding> m_bindings{};
    };

    StarDescriptorSetLayout(std::unordered_map<uint32_t, vk::DescriptorSetLayoutBinding> bindings)
        : m_bindings(std::move(bindings)) {};

    bool isCompatibleWith(const StarDescriptorSetLayout &compare) const;

    vk::DescriptorSetLayout getDescriptorSetLayout()
    {
        assert(this->m_descriptorSetLayout != VK_NULL_HANDLE && "Descriptor set layout has not been built. Call build() "
                                                              "on this object before attempting to get the layout");

        return this->m_descriptorSetLayout;
    };

    const std::unordered_map<uint32_t, vk::DescriptorSetLayoutBinding> &getBindings()
    {
        return this->m_bindings;
    }

    void prepRender(core::device::StarDevice &device);

    void cleanupRender(core::device::StarDevice &device);

  private:
    std::unordered_map<uint32_t, vk::DescriptorSetLayoutBinding> m_bindings;
    vk::DescriptorSetLayout m_descriptorSetLayout{VK_NULL_HANDLE};

    vk::DescriptorSetLayout buildSetLayout(star::core::device::StarDevice &device) const;
    // allow access to the descriptor writer
    friend class StarDescriptorWriter;
};

class StarDescriptorPool
{
  public:
    class Builder
    {
      public:
        Builder(core::device::StarDevice &device) : m_device(device) {};

        Builder &addPoolSize(vk::DescriptorType descriptorType, uint32_t count);
        Builder &setPoolFlags(vk::DescriptorPoolCreateFlags flags);
        Builder &setMaxSets(uint32_t count);
        std::unique_ptr<StarDescriptorPool> build() const;

      protected:
      private:
        core::device::StarDevice &m_device;
        std::vector<vk::DescriptorPoolSize> m_poolSizes;
        uint32_t m_maxSets = 50;
        vk::DescriptorPoolCreateFlags m_poolFlags{};
    };

    StarDescriptorPool(core::device::StarDevice &device, uint32_t maxSets, vk::DescriptorPoolCreateFlags poolFlags,
                       const std::vector<vk::DescriptorPoolSize> &poolSizes);
    ~StarDescriptorPool();

    vk::DescriptorPool getDescriptorPool();

    bool allocateDescriptorSet(const vk::DescriptorSetLayout descriptorSetLayout, vk::DescriptorSet &descriptorSets);

    void freeDescriptors(std::vector<vk::DescriptorSet> &descriptors) const;

    void resetPool();

  private:
    core::device::StarDevice &m_device;
    vk::DescriptorPool m_descriptorPool;

    // allow this class to read the private info of StarDescriptorSetLayout for construction
    friend class StarDescriptorWriter;
};

class StarDescriptorWriter
{
  public:
    StarDescriptorWriter(core::device::StarDevice &device, StarDescriptorSetLayout &setLayout,
                         StarDescriptorPool &pool);

    StarDescriptorWriter &writeBuffer(uint32_t binding, vk::DescriptorBufferInfo &bufferInfos);

    StarDescriptorWriter &writeImage(uint32_t binding, vk::DescriptorImageInfo &imageInfo);

    vk::DescriptorSet build();

    void overwrite(vk::DescriptorSet &set);

  private:
    struct FullDescriptorInfo
    {
        std::optional<vk::DescriptorBufferInfo> bufferInfo = std::optional<vk::DescriptorBufferInfo>();
        std::optional<vk::DescriptorImageInfo> imageInfo = std::optional<vk::DescriptorImageInfo>();
        vk::DescriptorType type;
        uint32_t binding;

        FullDescriptorInfo(vk::DescriptorBufferInfo &bufferInfo, vk::DescriptorType type, uint32_t binding)
            : bufferInfo(bufferInfo), type(type), binding(binding) {};

        FullDescriptorInfo(vk::DescriptorImageInfo &imageInfo, vk::DescriptorType type, uint32_t binding)
            : imageInfo(imageInfo), type(type), binding(binding) {};

        vk::WriteDescriptorSet getSetInfo()
        {
            auto fullSet = vk::WriteDescriptorSet{};
            fullSet.sType = vk::StructureType::eWriteDescriptorSet;
            fullSet.descriptorType = this->type;
            fullSet.dstBinding = this->binding;
            if (this->bufferInfo.has_value())
                fullSet.pBufferInfo = &this->bufferInfo.value();
            else if (this->imageInfo.has_value())
                fullSet.pImageInfo = &this->imageInfo.value();
            fullSet.descriptorCount = 1;

            return fullSet;
        }
    };

    vk::DescriptorSet m_allocatedSet{VK_NULL_HANDLE};
    core::device::StarDevice &m_device;
    StarDescriptorSetLayout &m_setLayout;
    StarDescriptorPool &m_pool;
    std::vector<FullDescriptorInfo> m_writeSets;
};
} // namespace star