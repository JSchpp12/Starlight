#pragma once

namespace star::core::device
{
class StarDevice;
}

namespace star::core
{
/// @brief Block until the raw Vulkan device is idle. Null-safe; does not tear down the task manager mid-run.
void WaitForDeviceIdle(core::device::StarDevice *device);
} // namespace star::core
