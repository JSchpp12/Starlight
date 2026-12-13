#pragma once

#include "StarTextures/Resources.hpp"
#include "StarTextures/Texture.hpp"
#include "StarTextures/TextureView.hpp"
#include "starlight/factory/TextureFactoryError.hpp"

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

namespace star::StarTextures::TextureFactory
{
/// @brief Create the image + VMA allocation for a new texture (no views or sampler), verifying hardware support.
/// @return The allocated resources, or the reason the image could not be created.
std::expected<std::shared_ptr<Resources>, TextureFactoryError> CreateImage(core::device::StarDevice &device,
                                                                           const Texture::Creators &creators,
                                                                           const vk::Format &baseFormat) noexcept;

/// @brief Low-level image + VMA allocation creation (no hardware verification).
std::expected<std::shared_ptr<Resources>, TextureFactoryError> CreateResource(
    core::device::StarDevice &device, const vk::Format &baseFormat, VmaAllocator &allocator,
    const VmaAllocationCreateInfo &allocationCreateInfo, const vk::ImageCreateInfo &imageCreateInfo,
    const std::string &allocationName) noexcept;

/// @brief Dedicated builder for a texture's image views from ordered view create infos.
/// @return The created views, or the reason they could not be created. Views created before the failure are destroyed
///         before returning.
std::expected<TextureView, TextureFactoryError> CreateViews(core::device::StarDevice &device, vk::Image image,
                                                            std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                            uint32_t mipmapLevels,
                                                            const std::string &debugName) noexcept;

/// @brief Create a sampler for a texture.
/// @return The sampler, or the reason it could not be created.
std::expected<vk::Sampler, TextureFactoryError> CreateImageSampler(core::device::StarDevice &device,
                                                                   const vk::SamplerCreateInfo &samplerCreateInfo,
                                                                   const std::string &debugName = {}) noexcept;

/// @brief Build a complete Texture for a newly allocated image once its resources (views/sampler) are attached.
/// @details noexcept: the Texture constructor only moves a shared_ptr and copies vk POD handles, and callers of this
/// wrapper (MakeTexture::createTexture, the CreateAllocatedTexture/CreateTexture paths) are themselves noexcept, so
/// a throw here would terminate instead of reaching their error paths.
Texture FinishNewAllocation(const Texture::Creators &creators, const vk::Format &baseFormat, uint32_t mipmapLevels,
                            std::shared_ptr<Resources> resources) noexcept;

/// @brief Build a complete Texture for a newly allocated image: creates and names the image/allocation, builds
///        and names the views, and assembles the final Texture. All debug names derive from
///        creators.allocationName.
/// @return The texture, or the reason it could not be created. Errors are propagated to the caller to report.
std::expected<Texture, TextureFactoryError> CreateAllocatedTexture(core::device::StarDevice &device,
                                                                   const Texture::Creators &creators,
                                                                   const vk::Format &baseFormat,
                                                                   std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                                   uint32_t mipmapLevels) noexcept;

/// @brief CreateAllocatedTexture with an additional image sampler, named from creators.allocationName.
std::expected<Texture, TextureFactoryError> CreateAllocatedTexture(core::device::StarDevice &device,
                                                                   const Texture::Creators &creators,
                                                                   const vk::Format &baseFormat,
                                                                   std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                                   uint32_t mipmapLevels,
                                                                   const vk::SamplerCreateInfo &samplerInfo) noexcept;

/// @brief Build a complete Texture for an externally owned Vulkan image: names the image, builds and names the
///        views, and assembles the final Texture. All debug names derive from debugName.
/// @return The texture, or the reason it could not be created. Errors are propagated to the caller to report.
std::expected<Texture, TextureFactoryError> CreateTexture(core::device::StarDevice &device,
                                                          const vk::Image &vulkanImage, const vk::Format &baseFormat,
                                                          std::span<const vk::ImageViewCreateInfo> viewInfos,
                                                          uint32_t mipmapLevels, const std::string &debugName,
                                                          const vk::Extent3D &resolution) noexcept;

/// @brief CreateTexture with an additional image sampler, named from debugName.
std::expected<Texture, TextureFactoryError> CreateTexture(
    core::device::StarDevice &device, const vk::Image &vulkanImage, const vk::Format &baseFormat,
    std::span<const vk::ImageViewCreateInfo> viewInfos, uint32_t mipmapLevels, const vk::SamplerCreateInfo &samplerInfo,
    const std::string &debugName, const vk::Extent3D &resolution) noexcept;

vk::DeviceSize CalculateSize(const vk::Format &baseFormat, const vk::Extent3D &baseExtent, const uint32_t &arrayLayers,
                             const vk::ImageType &imageType, const uint32_t &mipmapLevels);
} // namespace star::StarTextures::TextureFactory
