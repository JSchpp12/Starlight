#include "starlight/factory/TextureFactory.hpp"

#include "StarTextures/AllocatedResources.hpp"
#include "StarTextures/FormatInfo.hpp"
#include "logging/LoggingFactory.hpp"

#include <algorithm>
#include <cassert>
#include <expected>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <utility>

namespace star::StarTextures::TextureFactory
{
static TextureFactoryError::Kind ClassifyResult(vk::Result result) noexcept
{
    switch (result)
    {
    case vk::Result::eErrorOutOfHostMemory:
    case vk::Result::eErrorOutOfDeviceMemory:
    case vk::Result::eErrorOutOfPoolMemory:
    case vk::Result::eErrorMemoryMapFailed:
        return TextureFactoryError::Kind::out_of_memory;
    case vk::Result::eErrorDeviceLost:
        return TextureFactoryError::Kind::device_lost;
    case vk::Result::eErrorFormatNotSupported:
    case vk::Result::eErrorImageUsageNotSupportedKHR:
        return TextureFactoryError::Kind::unsupported_format;
    case vk::Result::eErrorUnknown:
        return TextureFactoryError::Kind::unknown;
    default:
        return TextureFactoryError::Kind::invalid_config;
    }
}

static TextureFactoryError MakeError(vk::Result result) noexcept
{
    // Preserve the exact Vulkan result alongside the coarse classification so callers can distinguish, for example,
    // an unsupported format from a malformed create info or an unexpected driver failure.
    return TextureFactoryError{ClassifyResult(result), result};
}

static void LogTextureAllocation(const std::string &name, const vk::Format &format,
                                 const vk::ImageCreateInfo &createInfo)
{
    core::logging::debug("Allocated texture \"", name, "\": ", createInfo.extent.width, "x", createInfo.extent.height,
                         "x", createInfo.extent.depth, ", format=", vk::to_string(format),
                         ", usage=", vk::to_string(createInfo.usage), ", mipLevels=", createInfo.mipLevels,
                         ", arrayLayers=", createInfo.arrayLayers);
}

static void LogExternalTextureWrap(const std::string &name, const vk::Format &format, const vk::Extent3D &extent,
                                   uint32_t mipLevels)
{
    core::logging::debug("Wrapped external texture \"", name, "\": ", extent.width, "x", extent.height, "x",
                         extent.depth, ", format=", vk::to_string(format),
                         ", usage=externally managed, mipLevels=", mipLevels);
}

static void VerifyImageCreateInfo(const vk::ImageCreateInfo &createInfo) noexcept
{
    assert(createInfo.extent.width != 0 && "width cannot be 0");
    assert(createInfo.extent.height != 0 && "height cannot be 0");
    assert(createInfo.extent.depth != 0 && "depth cannot be 0");
    assert(createInfo.mipLevels != 0 && "mip levels cannnot be 0");
    assert(createInfo.arrayLayers != 0 && "array layers cannot be 0");
    assert((createInfo.initialLayout == vk::ImageLayout::eUndefined) ||
           createInfo.initialLayout == vk::ImageLayout::ePreinitialized &&
               "Invalid initial layout according to vulkan specs");
    assert(createInfo.sharingMode == vk::SharingMode::eExclusive ||
           (createInfo.sharingMode == vk::SharingMode::eConcurrent && createInfo.queueFamilyIndexCount > 1) &&
               "Must have indices defined for shared resource");
}

static std::expected<VmaAllocation, TextureFactoryError> CreateAllocation(
    core::device::StarDevice &device, const vk::Format &baseFormat, VmaAllocator &allocator,
    const VmaAllocationCreateInfo &allocationCreateInfo, const vk::ImageCreateInfo &imageCreateInfo,
    vk::Image &textureImage, const std::string &allocationName) noexcept
{
    vk::ImageCreateInfo addFormat = vk::ImageCreateInfo(imageCreateInfo).setFormat(baseFormat);

    VmaAllocation allocation = VK_NULL_HANDLE;
    vk::Result result;
    {
        auto tmpResult = vmaCreateImage(allocator, (VkImageCreateInfo *)&addFormat, &allocationCreateInfo,
                                        (VkImage *)&textureImage, &allocation, nullptr);
        result = static_cast<vk::Result>(tmpResult);
    }

    if (result != vk::Result::eSuccess)
    {
        return std::unexpected(MakeError(result));
    }

#ifndef NDEBUG
    try
    {
        device.assignDebugName(vk::ObjectType::eImage, (uint64_t)(VkImage)(textureImage), allocationName);
        vmaSetAllocationName(allocator, allocation, (std::string(allocationName) + "_ALLOCATION").c_str());
    }
    catch (...)
    {
        vmaDestroyImage(allocator, textureImage, allocation);
        textureImage = VK_NULL_HANDLE;
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
#endif

    return allocation;
}

static std::optional<TextureFactoryError> VerifyNewAllocation(core::device::StarDevice &device,
                                                              const Texture::Creators &creators,
                                                              const vk::Format &baseFormat) noexcept
{
    // Build the effective create info with the baseFormat that CreateAllocation will actually use
    const vk::ImageCreateInfo effectiveInfo = vk::ImageCreateInfo(creators.createInfo).setFormat(baseFormat);

    if (!device.verifyImageCreate(effectiveInfo))
    {
        return TextureFactoryError{TextureFactoryError::Kind::unsupported_format};
    }

    return std::nullopt;
}

inline static uint32_t CeilDiv(const uint32_t &width, const uint32_t &height)
{
    return (width + height - 1) / height;
}

inline static vk::Extent3D GetLevelExtent(const vk::Extent3D &baseExtent, const uint32_t &level)
{
    return vk::Extent3D()
        .setWidth(std::max(1u, baseExtent.width >> level))
        .setHeight(std::max(1u, baseExtent.height >> level))
        .setDepth(std::max(1u, baseExtent.depth >> level));
}

std::expected<TextureView, TextureFactoryError> CreateViews(core::device::StarDevice &device, vk::Image image,
                                                            std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                            uint32_t mipmapLevels,
                                                            const std::string &debugName) noexcept
{
    TextureView textureView;

#ifndef NDEBUG
    size_t viewIndex = 0;
#endif

    try
    {
        for (const vk::ImageViewCreateInfo &viewInfo : viewInfos)
        {
            if (viewInfo.subresourceRange.levelCount != mipmapLevels)
            {
                textureView.destroy(device.getVulkanDevice());
                return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
            }

            assert(!textureView.contains(viewInfo.format, viewInfo.viewType) &&
                   "Duplicate format and view type requested. Only one view per format/view-type pair is supported");

            vk::ImageViewCreateInfo info = viewInfo;
            info.image = image;

            vk::ImageView view = device.getVulkanDevice().createImageView(info);

            // Store the view before naming it so the outer catch destroys every view created so far.
            if (!textureView.addView(info.format, info.viewType, view))
            {
                device.getVulkanDevice().destroyImageView(view);
                throw std::bad_alloc{};
            }

#ifndef NDEBUG
            if (!debugName.empty())
            {
                device.assignDebugName(vk::ObjectType::eImageView, (uint64_t)(VkImageView)(view),
                                       debugName + "_VIEW_" + std::to_string(viewIndex));
            }
            ++viewIndex;
#endif
        }
    }
    catch (const vk::SystemError &e)
    {
        textureView.destroy(device.getVulkanDevice());
        return std::unexpected(MakeError(static_cast<vk::Result>(e.code().value())));
    }
    catch (const std::bad_alloc &)
    {
        textureView.destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::out_of_memory});
    }
    catch (const std::exception &)
    {
        textureView.destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
    catch (...)
    {
        textureView.destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::unknown});
    }

    return textureView;
}

std::expected<std::shared_ptr<Resources>, TextureFactoryError> CreateImage(core::device::StarDevice &device,
                                                                           const Texture::Creators &creators,
                                                                           const vk::Format &baseFormat) noexcept
{
    if (std::optional<TextureFactoryError> error = VerifyNewAllocation(device, creators, baseFormat))
    {
        return std::unexpected(std::move(*error));
    }

    return CreateResource(device, baseFormat, device.getAllocator().get(), creators.allocationCreateInfo,
                          creators.createInfo, creators.allocationName);
}

std::expected<std::shared_ptr<Resources>, TextureFactoryError> CreateResource(
    core::device::StarDevice &device, const vk::Format &baseFormat, VmaAllocator &allocator,
    const VmaAllocationCreateInfo &allocationCreateInfo, const vk::ImageCreateInfo &imageCreateInfo,
    const std::string &allocationName) noexcept
{
    VerifyImageCreateInfo(imageCreateInfo);

    vk::Image image;
    std::expected<VmaAllocation, TextureFactoryError> allocation =
        CreateAllocation(device, baseFormat, allocator, allocationCreateInfo, imageCreateInfo, image, allocationName);
    if (!allocation)
    {
        return std::unexpected(std::move(allocation.error()));
    }

    try
    {
        LogTextureAllocation(allocationName, baseFormat, imageCreateInfo);
        return std::make_shared<AllocatedResources>(image, *allocation, allocator);
    }
    catch (const std::bad_alloc &)
    {
        vmaDestroyImage(allocator, image, *allocation);
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::out_of_memory});
    }
    catch (const std::exception &)
    {
        vmaDestroyImage(allocator, image, *allocation);
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
    catch (...)
    {
        vmaDestroyImage(allocator, image, *allocation);
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::unknown});
    }
}

Texture FinishNewAllocation(const Texture::Creators &creators, const vk::Format &baseFormat, uint32_t mipmapLevels,
                            std::shared_ptr<Resources> resources) noexcept
{
    return Texture(std::move(resources), baseFormat, mipmapLevels, creators.createInfo.extent);
}

std::expected<Texture, TextureFactoryError> CreateAllocatedTexture(core::device::StarDevice &device,
                                                                   const Texture::Creators &creators,
                                                                   const vk::Format &baseFormat,
                                                                   std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                                   uint32_t mipmapLevels) noexcept
{
    std::expected<std::shared_ptr<Resources>, TextureFactoryError> resources =
        CreateImage(device, creators, baseFormat);
    if (!resources)
    {
        return std::unexpected(std::move(resources.error()));
    }

    std::expected<TextureView, TextureFactoryError> views =
        CreateViews(device, (*resources)->image, viewInfos, mipmapLevels, creators.allocationName);
    if (!views)
    {
        // Resources are not owned by a Texture yet, so release the image/allocation before propagating.
        (*resources)->cleanupRender(device.getVulkanDevice());
        return std::unexpected(std::move(views.error()));
    }

    (*resources)->views = std::move(*views);

    return FinishNewAllocation(creators, baseFormat, mipmapLevels, std::move(*resources));
}

std::expected<Texture, TextureFactoryError> CreateAllocatedTexture(core::device::StarDevice &device,
                                                                   const Texture::Creators &creators,
                                                                   const vk::Format &baseFormat,
                                                                   std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                                   uint32_t mipmapLevels,
                                                                   const vk::SamplerCreateInfo &samplerInfo) noexcept
{
    std::expected<std::shared_ptr<Resources>, TextureFactoryError> resources =
        CreateImage(device, creators, baseFormat);
    if (!resources)
    {
        return std::unexpected(std::move(resources.error()));
    }

    std::expected<TextureView, TextureFactoryError> views =
        CreateViews(device, (*resources)->image, viewInfos, mipmapLevels, creators.allocationName);
    if (!views)
    {
        // Resources are not owned by a Texture yet, so release the image/allocation before propagating.
        (*resources)->cleanupRender(device.getVulkanDevice());
        return std::unexpected(std::move(views.error()));
    }

    (*resources)->views = std::move(*views);

    std::expected<vk::Sampler, TextureFactoryError> sampler =
        CreateImageSampler(device, samplerInfo, creators.allocationName);
    if (!sampler)
    {
        // Resources are not owned by a Texture yet, so release the image/allocation before propagating.
        (*resources)->cleanupRender(device.getVulkanDevice());
        return std::unexpected(std::move(sampler.error()));
    }

    (*resources)->sampler = *sampler;

    return FinishNewAllocation(creators, baseFormat, mipmapLevels, std::move(*resources));
}

std::expected<Texture, TextureFactoryError> CreateTexture(core::device::StarDevice &device,
                                                          const vk::Image &vulkanImage, const vk::Format &baseFormat,
                                                          std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                          uint32_t mipmapLevels, const std::string &debugName,
                                                          const vk::Extent3D &resolution) noexcept
{
#ifndef NDEBUG
    try
    {
        device.assignDebugName(vk::ObjectType::eImage, (uint64_t)(VkImage)(vulkanImage), debugName);
    }
    catch (...)
    {
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
#endif

    std::expected<TextureView, TextureFactoryError> views =
        CreateViews(device, vulkanImage, viewInfos, mipmapLevels, debugName);
    if (!views)
    {
        return std::unexpected(std::move(views.error()));
    }

    try
    {
        auto resources = std::make_shared<Resources>(vulkanImage, *views);

        LogExternalTextureWrap(debugName, baseFormat, resolution, mipmapLevels);

        return Texture(std::move(resources), baseFormat, mipmapLevels, resolution);
    }
    catch (const std::bad_alloc &)
    {
        // The image is externally owned, but the views created above are ours to release.
        views->destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::out_of_memory});
    }
    catch (...)
    {
        // The image is externally owned, but the views created above are ours to release.
        views->destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::unknown});
    }
}

std::expected<Texture, TextureFactoryError> CreateTexture(
    core::device::StarDevice &device, const vk::Image &vulkanImage, const vk::Format &baseFormat,
    std::span<const vk::ImageViewCreateInfo> viewInfos, uint32_t mipmapLevels, const vk::SamplerCreateInfo &samplerInfo,
    const std::string &debugName, const vk::Extent3D &resolution) noexcept
{
#ifndef NDEBUG
    try
    {
        device.assignDebugName(vk::ObjectType::eImage, (uint64_t)(VkImage)(vulkanImage), debugName);
    }
    catch (...)
    {
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
#endif

    std::expected<TextureView, TextureFactoryError> views =
        CreateViews(device, vulkanImage, viewInfos, mipmapLevels, debugName);
    if (!views)
    {
        return std::unexpected(std::move(views.error()));
    }

    std::expected<vk::Sampler, TextureFactoryError> sampler = CreateImageSampler(device, samplerInfo, debugName);
    if (!sampler)
    {
        // The image is externally owned, but the views created above are ours to release.
        views->destroy(device.getVulkanDevice());
        return std::unexpected(std::move(sampler.error()));
    }

    try
    {
        auto resources = std::make_shared<Resources>(vulkanImage, *views, *sampler);

        LogExternalTextureWrap(debugName, baseFormat, resolution, mipmapLevels);

        return Texture(std::move(resources), baseFormat, mipmapLevels, resolution);
    }
    catch (const std::bad_alloc &)
    {
        // The image is externally owned, but the sampler and views created above are ours to release.
        device.getVulkanDevice().destroySampler(*sampler);
        views->destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::out_of_memory});
    }
    catch (...)
    {
        // The image is externally owned, but the sampler and views created above are ours to release.
        device.getVulkanDevice().destroySampler(*sampler);
        views->destroy(device.getVulkanDevice());
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::unknown});
    }
}

std::expected<vk::Sampler, TextureFactoryError> CreateImageSampler(core::device::StarDevice &device,
                                                                   const vk::SamplerCreateInfo &samplerCreateInfo,
                                                                   const std::string &debugName) noexcept
{
    vk::Sampler sampler{};

    try
    {
        sampler = device.getVulkanDevice().createSampler(samplerCreateInfo);
    }
    catch (const vk::SystemError &e)
    {
        return std::unexpected(MakeError(static_cast<vk::Result>(e.code().value())));
    }
    catch (const std::exception &)
    {
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
    catch (...)
    {
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::unknown});
    }

#ifndef NDEBUG
    try
    {
        if (!debugName.empty())
        {
            device.assignDebugName(vk::ObjectType::eSampler, (uint64_t)(VkSampler)(sampler), debugName + "_SAMPLER");
        }
    }
    catch (...)
    {
        device.getVulkanDevice().destroySampler(sampler);
        return std::unexpected(TextureFactoryError{TextureFactoryError::Kind::invalid_config});
    }
#endif

    return sampler;
}

vk::DeviceSize CalculateSize(const vk::Format &baseFormat, const vk::Extent3D &baseExtent, const uint32_t &arrayLayers,
                             const vk::ImageType &imageType, const uint32_t &mipmapLevels)
{
    const FormatInfo info{FormatInfo::Create(baseFormat)};
    vk::DeviceSize totalSize{0};

    for (uint32_t i = 0; i < mipmapLevels; i++)
    {
        auto levelExtent = GetLevelExtent(baseExtent, i);

        if (imageType == vk::ImageType::e1D)
        {
            levelExtent.height = 1;
            levelExtent.width = 1;
        }
        else if (imageType == vk::ImageType::e2D)
        {
            levelExtent.depth = 1;
        }

        vk::DeviceSize levelBytes = 0;

        if (info.blockCompressed)
        {
            const uint32_t bx = CeilDiv(levelExtent.width, info.blockExtent.width);
            const uint32_t by = CeilDiv(levelExtent.height, info.blockExtent.height);
            const uint32_t bz = CeilDiv(levelExtent.depth, info.blockExtent.depth);
            levelBytes = static_cast<vk::DeviceSize>(bx) * static_cast<vk::DeviceSize>(by) *
                         static_cast<vk::DeviceSize>(bz) * static_cast<vk::DeviceSize>(info.blockBytes);
        }
        else
        {
            levelBytes =
                static_cast<vk::DeviceSize>(levelExtent.width) * static_cast<vk::DeviceSize>(levelExtent.height) *
                static_cast<vk::DeviceSize>(levelExtent.depth) * static_cast<vk::DeviceSize>(info.bytesPerPixel);
        }

        totalSize += levelBytes;
    }

    return totalSize;
}
} // namespace star::StarTextures::TextureFactory
