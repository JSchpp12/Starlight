#pragma once

#include "graphics/StarTextures/Texture.hpp"
#include "starlight/core/Exceptions.hpp"
#include "starlight/factory/TextureFactory.hpp"

#include <string>

namespace star::wrappers::graphics::policies
{
struct GenericImageCreateAllocatePolicy
{
    vk::Extent3D extent;
    vk::Format format;
    vk::ImageType imageType{vk::ImageType::e2D};
    vk::ImageUsageFlags usageFlags{vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eTransferSrc};
    std::string allocationName;
    VmaAllocationCreateInfo allocationCreateInfo;
    mutable VmaAllocator allocator;
    star::core::device::StarDevice *device = nullptr;

    star::StarTextures::Texture create() const
    {
        auto createInfo = vk::ImageCreateInfo()
                              .setExtent(extent)
                              .setUsage(usageFlags)
                              .setImageType(imageType)
                              .setMipLevels(1)
                              .setArrayLayers(1)
                              .setTiling(vk::ImageTiling::eOptimal)
                              .setInitialLayout(vk::ImageLayout::eUndefined)
                              .setSamples(vk::SampleCountFlagBits::e1)
                              .setSharingMode(vk::SharingMode::eExclusive);

        auto resources = star::StarTextures::TextureFactory::CreateResource(
            *device, format, allocator, allocationCreateInfo, createInfo, allocationName);
        const uint32_t mipmapLevels = createInfo.mipLevels;

        if (!resources.has_value())
        {
            const star::StarTextures::TextureFactory::TextureFactoryError &error = resources.error();

            std::string message = "Failed to create image resource '" + allocationName +
                                  "': TextureFactoryError kind " + std::to_string(static_cast<int>(error.kind));

            // eSuccess means the failure did not come from a Vulkan call, so only report an actual Vulkan result.
            if (error.result != vk::Result::eSuccess)
            {
                message += " (vk::Result: " + vk::to_string(error.result) + ")";
            }

            STAR_THROW(message);
        }

        return star::StarTextures::Texture(resources.value(), format, mipmapLevels, createInfo.extent);
    }
};
} // namespace star::wrappers::graphics::policies