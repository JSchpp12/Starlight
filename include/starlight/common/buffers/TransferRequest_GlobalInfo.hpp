#pragma once

#include "StarCamera.hpp"
#include "TransferRequest_Buffer.hpp"

#include <glm/glm.hpp>

namespace star::TransferRequest
{
class GlobalInfo : public Buffer
{
  public:
    GlobalInfo(const StarCamera &camera, std::vector<uint32_t> queueFamilyIndices)
        : m_camera(camera), m_queueFamilyIndices(std::move(queueFamilyIndices))
    {
    }

    virtual ~GlobalInfo() = default;

    std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    std::unique_ptr<StarBuffers::Buffer> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    void writeDataToStageBuffer(StarBuffers::Buffer &buffer) const override;

  private:
    const StarCamera m_camera;
    std::vector<uint32_t> m_queueFamilyIndices;

    struct GlobalUniformBufferObject
    {
        alignas(16) glm::mat4 proj;
        alignas(16) glm::mat4 view;
        alignas(16) glm::mat4
            inverseView; // used to extrapolate camera position, can be used to convert from camera to world space
    };
};
} // namespace star::TransferRequest