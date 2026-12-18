#pragma once

#ifndef NDEBUG
#ifndef VMA_DEBUG_INITIALIZE_ALLOCATIONS
#define VMA_DEBUG_INITIALIZE_ALLOCATIONS 1
#endif
#endif

#include <vk_mem_alloc.h>

#include <vulkan/vulkan.hpp>

namespace star
{
class Allocator
{
  public:
    class AllocationBuilder
    {
      public:
        AllocationBuilder() = default;
        AllocationBuilder &setFlags(VmaAllocationCreateFlags nFlags)
        {
            this->m_flags = nFlags;
            return *this;
        };
        AllocationBuilder &setUsage(VmaMemoryUsage nUsage)
        {
            this->m_usage = nUsage;
            return *this;
        }
        AllocationBuilder &setMemoryRequiredFlags(vk::MemoryPropertyFlags nRequiredFlags)
        {
            (void)nRequiredFlags;
            return *this;
        }
        AllocationBuilder &setMemoryPreferredFlags(vk::MemoryPropertyFlags nPreferredFlags)
        {
            this->m_preferredFlags = nPreferredFlags;
            return *this;
        }
        AllocationBuilder &setMemoryTypeBits(uint32_t nMemoryTypeBits)
        {
            this->m_memoryTypeBits = nMemoryTypeBits;
            return *this;
        }
        AllocationBuilder &setPriority(float nPriority)
        {
            this->m_priority = nPriority;
            return *this;
        }
        VmaAllocationCreateInfo build()
        {
            VmaAllocationCreateInfo info = VmaAllocationCreateInfo();
            info.flags = this->m_flags;
            info.usage = this->m_usage;
            info.preferredFlags = static_cast<VkMemoryPropertyFlags>(this->m_preferredFlags);
            info.memoryTypeBits = this->m_memoryTypeBits;
            info.priority = this->m_priority;

            return info;
        }

      private:
        VmaAllocationCreateFlags m_flags{};
        VmaMemoryUsage m_usage{};
        vk::MemoryPropertyFlags m_preferredFlags{};
        uint32_t m_memoryTypeBits = 0;
        float m_priority = 0.0f;
    };

    Allocator() = default;
    Allocator(vk::Device device, vk::PhysicalDevice physicalDevice, vk::Instance instance);

    VmaAllocator &get()
    {
        return this->m_allocator;
    }

    void cleanupRender();

  protected:
    VmaAllocator m_allocator = VmaAllocator();
};
} // namespace star