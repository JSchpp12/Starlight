#pragma once

#include "StarTextures/TextureView.hpp"
#include "core/device/StarDevice.hpp"

#include <vulkan/vulkan.hpp>

#include <optional>

namespace star::StarTextures
{
class Resources
{
  public:
    vk::Image image = vk::Image();
    TextureView views = TextureView();
    std::optional<vk::Sampler> sampler = std::nullopt;
    vk::ImageLayout trackedImageLayout = vk::ImageLayout::eUndefined;

    Resources(const vk::Image &image);
    Resources(const vk::Image &image, const TextureView &views);
    Resources(const vk::Image &image, const TextureView &views, const vk::Sampler &sampler);
    virtual ~Resources() = default; 
    Resources(const Resources &) = delete;
    Resources &operator=(const Resources &) = delete;
    Resources(Resources &&) = default;
    Resources &operator=(Resources &&) = default;

    /// @brief Release the sampler and views. Virtual so an AllocatedResources can also destroy its VMA image.
    virtual void cleanupRender(vk::Device &device);
};

} // namespace star::StarTextures