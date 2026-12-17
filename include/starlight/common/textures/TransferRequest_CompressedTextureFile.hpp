#pragma once

#include "SharedCompressedTexture.hpp"
#include "StarTextures/Texture.hpp"
#include "TransferRequest_Texture.hpp"

#include <ktx.h>

#include <memory>
#include <string>
#include <vector>

namespace star::TransferRequest
{
class CompressedTextureFile : public TransferRequest::Texture
{
  public:
    CompressedTextureFile(uint32_t graphicsQueueFamilyIndex, vk::PhysicalDeviceProperties deviceProperties,
                          std::unique_ptr<SharedCompressedTexture> compressedTexture)
        : m_graphicsQueueFamilyIndex(std::move(graphicsQueueFamilyIndex)), m_deviceProperties(std::move(deviceProperties)),
          m_compressedTexture(std::move(compressedTexture)) {};

    virtual std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    virtual std::unique_ptr<star::StarTextures::Texture> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    virtual void copyFromTransferSRCToDST(StarBuffers::Buffer &srcBuffer, StarTextures::Texture &dst,
                                          vk::CommandBuffer &commandBuffer) const override;

    virtual void writeDataToStageBuffer(StarBuffers::Buffer &stagingBuffer) const override;

    virtual std::string getDebugDescription() const override;

    static bool IsFileCompressedTexture(const std::string &filePath);

  private:
    uint32_t m_graphicsQueueFamilyIndex;
    vk::PhysicalDeviceProperties m_deviceProperties;
    std::unique_ptr<SharedCompressedTexture> m_compressedTexture = nullptr;
};
} // namespace star::TransferRequest