#pragma once

#include "TransferRequest_Buffer.hpp"
#include "starlight/virtual/StarEntity.hpp"

#include <glm/glm.hpp>

namespace star::TransferRequest
{
class InstanceModelInfo : public star::TransferRequest::Buffer
{
  public:
    InstanceModelInfo(const std::vector<star::StarEntity> &objectInstances, const uint32_t &graphicsQueueFamilyIndex,
                      const vk::DeviceSize &minUniformBufferOffsetAlignment)
        : m_displayMatrixInfo(std::vector<glm::mat4>(objectInstances.size())),
          m_graphicsQueueFamilyIndex(graphicsQueueFamilyIndex),
          m_minUniformBufferOffsetAlignment(minUniformBufferOffsetAlignment)
    {
        for (size_t i = 0; i < objectInstances.size(); i++)
        {
            m_displayMatrixInfo[i] = objectInstances[i].getDisplayMatrix();
        }
    }

    std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    std::unique_ptr<StarBuffers::Buffer> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    void writeDataToStageBuffer(StarBuffers::Buffer &buffer) const override;

  protected:
    std::vector<glm::mat4> m_displayMatrixInfo;
    const uint32_t m_graphicsQueueFamilyIndex;
    const vk::DeviceSize m_minUniformBufferOffsetAlignment;
};
} // namespace star::TransferRequest