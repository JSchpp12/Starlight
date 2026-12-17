#pragma once

#include "TransferRequest_Buffer.hpp"

#include <vector>

namespace star::TransferRequest
{
class IndicesInfo : public Buffer
{
  public:
    IndicesInfo(const uint32_t &graphicsQueueFamilyIndex, std::vector<uint32_t> indices)
        : m_graphicsQueueFamilyIndex(graphicsQueueFamilyIndex), m_indices(indices)
    {
    }

    std::unique_ptr<StarBuffers::Buffer> createStagingBuffer(core::device::StarDevice &device) const override;

    std::unique_ptr<StarBuffers::Buffer> createFinal(
        core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const override;

    void writeDataToStageBuffer(StarBuffers::Buffer &buffer) const override;

  protected:
    const uint32_t m_graphicsQueueFamilyIndex;
    const std::vector<uint32_t> m_indices;
};
} // namespace star::TransferRequest