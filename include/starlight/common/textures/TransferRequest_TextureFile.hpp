#pragma once

#include "TransferRequest_Texture.hpp"

#include "starlight/structs/ImageFileInfo.hpp"

#include <string>

namespace star::TransferRequest
{
class TextureFile : public Texture
{
  public:
    TextureFile(uint32_t graphicsQueueFamilyIndex, vk::PhysicalDeviceProperties deviceProperties,
                std::string imagePath);

    virtual std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    virtual std::unique_ptr<star::StarTextures::Texture> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    virtual void copyFromTransferSRCToDST(StarBuffers::Buffer &srcBuffer, StarTextures::Texture &dst,
                                          vk::CommandBuffer &commandBuffer) const override;

    virtual void writeDataToStageBuffer(StarBuffers::Buffer &stagingBuffer) const override;

    virtual std::string getDebugDescription() const override;

  protected:
  private:
    uint32_t m_graphicsQueueFamilyIndex;
    vk::PhysicalDeviceProperties m_deviceProperties;
    std::string m_imagePath;
    ImageFileInfo m_imageInfo;
};
} // namespace star::TransferRequest