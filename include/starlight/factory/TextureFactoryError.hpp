#pragma once

#include <vulkan/vulkan.hpp>

namespace star::StarTextures::TextureFactory
{
/// @brief Reason a texture factory operation failed. Callers build their own human-readable messages from this.
struct TextureFactoryError
{
    enum class Kind
    {
        invalid_config,
        unsupported_format,
        out_of_memory,
        device_lost,
        unknown
    };

    Kind kind = Kind::unknown;

    /// @brief Exact Vulkan result reported by the failing call, when the failure originated from Vulkan.
    vk::Result result = vk::Result::eSuccess;
};
} // namespace star::StarTextures::TextureFactory
