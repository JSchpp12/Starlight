#pragma once

#include "Light.hpp"
#include "ManagerController_RenderResource_Buffer.hpp"

#include <vector>

namespace star::ManagerController::RenderResource
{
class LightInfo : public ManagerController::RenderResource::Buffer
{
  public:
    LightInfo(uint8_t numFramesInFlight, const std::shared_ptr<std::vector<Light>> lights)
        : m_lights(lights), m_lastWriteNumLights(std::vector<uint32_t>(numFramesInFlight))
    {
    }
    virtual ~LightInfo() = default;

    vk::PipelineStageFlags waitStage() const override
    {
        return vk::PipelineStageFlagBits::eFragmentShader;
    }

  protected:
    const std::shared_ptr<std::vector<Light>> m_lights;
    std::vector<uint32_t> m_lastWriteNumLights;

    std::unique_ptr<TransferRequest::Buffer> createTransferRequest(core::device::DeviceContext &context,
                                                                   uint8_t frameInFlightIndex) override;

    bool doesFrameInFlightDataNeedUpdated(const common::FrameTracker &frameTracker) const override;
};
} // namespace star::ManagerController::RenderResource