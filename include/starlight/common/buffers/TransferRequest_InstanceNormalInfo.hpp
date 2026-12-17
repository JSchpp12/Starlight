#pragma once

#include "TransferRequest_Buffer.hpp"
#include "starlight/virtual/StarEntity.hpp"

#include <glm/glm.hpp>

namespace star::TransferRequest
{
class InstanceNormalInfo : public Buffer
{
  public:
    InstanceNormalInfo(const std::vector<StarEntity> &objectInstances, const uint32_t &graphicsQueueFamilyIndex,
                       const vk::DeviceSize &minUniformBufferOffsetAlignment)
        : m_graphicsQueueFamilyIndex(graphicsQueueFamilyIndex),
          m_minUniformBufferOffsetAlignment(minUniformBufferOffsetAlignment),
          m_normalMatrixInfo(std::vector<glm::mat4>(objectInstances.size()))
    {
        for (size_t i = 0; i < objectInstances.size(); i++)
        {
            m_normalMatrixInfo[i] = objectInstances[i].getDisplayMatrix();
        }
    }

    std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    std::unique_ptr<StarBuffers::Buffer> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    void writeDataToStageBuffer(StarBuffers::Buffer &buffer) const override;

  protected:
    const uint32_t m_graphicsQueueFamilyIndex;
    const vk::DeviceSize m_minUniformBufferOffsetAlignment;
    std::vector<glm::mat4> m_normalMatrixInfo = std::vector<glm::mat4>();
};
} // namespace star::TransferRequest