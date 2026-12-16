#include "starlight/core/helper/device/DeviceHelpers.hpp"

#include "core/device/StarDevice.hpp"

namespace star::core
{
void WaitForDeviceIdle(core::device::StarDevice *device)
{
    if (device != nullptr)
        device->getVulkanDevice().waitIdle();
}
} // namespace star::core
