#pragma once

#include "device/StarDevice.hpp"

#include <vulkan/vulkan.hpp>

namespace star
{
class StarRenderPass
{
  public:
    StarRenderPass(core::device::StarDevice &device) : m_device(device) {};
    virtual ~StarRenderPass();

  protected:
    core::device::StarDevice &m_device;
    vk::RenderPass m_renderPass;
};
} // namespace star