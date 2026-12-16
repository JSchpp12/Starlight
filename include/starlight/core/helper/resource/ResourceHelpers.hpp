#pragma once

#include <cstdint>

namespace star
{
struct Handle;
}

namespace star::core::device
{
class StarDevice;
}

namespace star::core::device::manager
{
class Image;
class Buffer;
} // namespace star::core::device::manager

namespace star::core
{
/// @brief Result of trying to delete a published image/buffer resource record.
enum class PublishedResourceDeleteResult : std::uint8_t
{
    /// @brief The resource was ready and its deletion was requested.
    Deleted,
    /// @brief The resource belongs to a known manager but its producer has not published it yet.
    Deferred,
    /// @brief The handle type is neither an image nor a buffer resource.
    UnknownType,
};

/// @brief Request deletion of a published image/buffer resource when its producer has published it.
PublishedResourceDeleteResult TryDeletePublishedResource(core::device::StarDevice &device,
                                                         core::device::manager::Image &imageManager,
                                                         core::device::manager::Buffer &bufferManager,
                                                         const Handle &handle);
} // namespace star::core
