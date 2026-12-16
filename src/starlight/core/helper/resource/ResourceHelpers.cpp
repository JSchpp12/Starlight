#include "starlight/core/helper/resource/ResourceHelpers.hpp"

#include "core/device/StarDevice.hpp"
#include "core/device/managers/Buffer.hpp"
#include "core/device/managers/Image.hpp"

#include <star_common/Handle.hpp>

namespace star::core
{
PublishedResourceDeleteResult TryDeletePublishedResource(core::device::StarDevice &device,
                                                         core::device::manager::Image &imageManager,
                                                         core::device::manager::Buffer &bufferManager,
                                                         const Handle &handle)
{
    if (handle.getType() == imageManager.getHandleType())
    {
        if (!imageManager.isReady(handle))
            return PublishedResourceDeleteResult::Deferred;
        imageManager.deleteRequest(device, handle);
        return PublishedResourceDeleteResult::Deleted;
    }

    if (handle.getType() == bufferManager.getHandleType())
    {
        if (!bufferManager.isReady(handle))
            return PublishedResourceDeleteResult::Deferred;
        bufferManager.deleteRequest(device, handle);
        return PublishedResourceDeleteResult::Deleted;
    }

    return PublishedResourceDeleteResult::UnknownType;
}
} // namespace star::core
