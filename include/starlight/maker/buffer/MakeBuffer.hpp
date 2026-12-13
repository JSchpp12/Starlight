#pragma once

#include "starlight/wrappers/graphics/StarBuffers/Buffer.hpp"

#include <star_common/Maker.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <optional>
#include <string>
#include <utility>

namespace star::maker::buffer
{
/// @brief Error produced when a buffer cannot be created.
struct BufferMakeError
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

/// @brief Builds a buffer from a newly allocated Vulkan buffer.
struct MakeBuffer : public star::common::Maker<MakeBuffer, star::StarBuffers::Buffer, BufferMakeError>
{
    explicit MakeBuffer(core::device::StarDevice &device);

    MakeBuffer &setCreateInfo(VmaAllocationCreateInfo nAllocInfo, vk::BufferCreateInfo nCreateInfo,
                              std::string nAllocationName);

    MakeBuffer &setInstanceCount(uint32_t nInstanceCount);

    MakeBuffer &setInstanceSize(vk::DeviceSize nInstanceSize);

    MakeBuffer &setMinOffsetAlignment(vk::DeviceSize nMinOffsetAlignment);

    /// @brief Framework hooks for the shared make() implementation in star_common/Maker.hpp: produce builds
    /// one buffer (configuration pre-checks report their errors here too) and mapException classifies an
    /// exception escaping produce. Not intended for direct use by callers of make.
    [[nodiscard]] std::expected<star::StarBuffers::Buffer, BufferMakeError> produce();

    [[nodiscard]] BufferMakeError mapException(std::exception_ptr exception);

  private:
    star::StarBuffers::Buffer createBuffer();

    core::device::StarDevice &m_device;
    std::optional<star::StarBuffers::Buffer::Creators> m_createNewAllocationInfo = std::nullopt;
    uint32_t m_instanceCount = 0;
    vk::DeviceSize m_instanceSize = 0;
    vk::DeviceSize m_minOffsetAlignment = 1;
};
} // namespace star::maker::buffer
