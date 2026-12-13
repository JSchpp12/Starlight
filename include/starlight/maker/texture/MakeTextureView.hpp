#pragma once

#include "starlight/factory/TextureFactoryError.hpp"
#include "starlight/wrappers/graphics/StarTextures/TextureView.hpp"

#include <star_common/Maker.hpp>

#include <vulkan/vulkan.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <string>
#include <vector>

namespace star::core::device
{
class StarDevice;
} // namespace star::core::device

namespace star::maker::texture
{
/// @brief Error produced when a texture view cannot be created.
struct TextureViewMakeError
{
    enum class Cause
    {
        invalid_config,
        out_of_memory,
        device_lost
    };

    Cause cause;
    std::string detail;
};

/// @brief Accumulates image view create information and builds TextureView objects for a given image.
class MakeTextureView
    : public star::common::Maker<MakeTextureView, star::StarTextures::TextureView, TextureViewMakeError>
{
  public:
    explicit MakeTextureView(core::device::StarDevice &device);

    /// @brief Add a view create info. Views are kept in insertion order.
    MakeTextureView &addViewInfo(const vk::ImageViewCreateInfo &info);

    /// @brief Set the image the views will reference.
    MakeTextureView &setImage(vk::Image image);

    /// @brief Set the number of mip levels each view must cover.
    MakeTextureView &setMipmapLevels(uint32_t mipmapLevels);

    /// @brief Set the base name used to label the created views for the validation layers.
    MakeTextureView &setDebugName(std::string debugName);

    /// @brief Framework hooks for the shared make() implementation in star_common/Maker.hpp: produce builds
    /// one texture view (configuration pre-checks report their errors here too) and mapException classifies
    /// an exception escaping produce. Not intended for direct use by callers of make.
    [[nodiscard]] std::expected<star::StarTextures::TextureView, TextureViewMakeError> produce();

    [[nodiscard]] TextureViewMakeError mapException(std::exception_ptr exception);

  private:
    std::expected<star::StarTextures::TextureView, star::StarTextures::TextureFactory::TextureFactoryError>
    createView() noexcept;

    core::device::StarDevice &m_device;
    vk::Image m_image{VK_NULL_HANDLE};
    uint32_t m_mipmapLevels = 1;
    std::string m_debugName;

    std::vector<vk::ImageViewCreateInfo> m_views;
};
} // namespace star::maker::texture
